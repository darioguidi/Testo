#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <string.h>

// storing row data and lenght
typedef struct erow {
	int size; 
	char *chars;
} erow;

// Stato originale del terminale: struct configurazione, dimensioni
struct editorConfig {
	
	// Cursor position nel testo: cx = byte nella riga, cy = numero di riga
	int cx;
	int cy;

	// Prima riga e prima colonna visibili (scroll)
	int rowoff;
	int coloff;

	// Window size
	int screencols;
	int screenrows;

	// Terminal configuration
	struct termios origin_raw;
	
	// Rows stored to be printed
	int numrows;
	erow *row;
};
struct editorConfig E;

enum editorKey {
	BACKSPACE = 127,
	ARROW_LEFT = 1000,
	ARROW_RIGHT,
	ARROW_UP,
	ARROW_DOWN,
	PAGE_UP,
	PAGE_DOWN,
	HOME_KEY,
	END_KEY,
	DEL_KEY
};

// Append Buffer
struct aBuffer {
	char *buffer;
	int len;
};


#define TESTO_VERSION "0.0.1"
#define CTRL_KEY(k) ((k) & 0x1f)
#define ABUFFER_INIT {NULL, 0} // construtor for aBuffer type

// Stili del testo, combinabili tra loro
#define STYLE_BOLD   (1 << 0)
#define STYLE_ITALIC (1 << 1)
#define STYLE_CODE   (1 << 2)
#define STYLE_QUOTE  (1 << 3)
#define STYLE_MARKER (1 << 4) // simboli di formattazione: ** * ` >

// I byte 10xxxxxx continuano un carattere UTF-8 (es. le lettere accentate)
#define IS_UTF8_CONT(c) (((unsigned char)(c) & 0xC0) == 0x80)


/*
 * In caso di qualsiasi errore si chiama questa funzione
 * esegue refresh dello screen e chiama la exit(1) cioè con errore, il programma viene interrotto
 */
void die(const char *s) {
	// Pulizia schermo e cursore a inizio schermo
	write(STDOUT_FILENO, "\x1b[2J", 4);
	write(STDOUT_FILENO, "\x1b[H", 3);

	perror(s);
	exit(1);
}


/*
 * Calcolo dimensioni del terminale utilizzando il cursore. 
 */
int getCursorPosition(int *rows, int *cols) {
	char buf[32];
	unsigned int i = 0;

	if (write(STDOUT_FILENO, "\x1b[6n", 4) != 4) return -1;

	while (i < sizeof(buf) - 1) {
		if (read(STDIN_FILENO, &buf[i], 1) != 1) break;
    	if (buf[i] == 'R') break;
    	i++;
	}

	buf[i] = '\0';

  	if (buf[0] != '\x1b' || buf[1] != '[') return -1;
  	if (sscanf(&buf[2], "%d;%d", rows, cols) != 2) return -1;

	return 0;
}

/*
 * Calcola le dimensioni della finestra da terminale
 * IOCTL = Input Output Control
 * request al kernel TIOCTRLWINS = Terminal Input Output Control Window Size 
 */
int getWindowSize(int *cols, int *rows) {
	
	// Contenene dimensioni terminale
	struct winsize ws;

	if ( (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) || (ws.ws_col == 0) ) {
    	if (write(STDOUT_FILENO, "\x1b[999C\x1b[999B", 12) != 12) return -1;
		int pos = getCursorPosition(rows, cols);
		return pos;
	} else {
		// Salvatagio dimensioni terminale in struct globale
		*cols = ws.ws_col;
		*rows = ws.ws_row;
		return 0;
	}
}

/*
 * Inserisce una nuova riga di testo in posizione at
 */
void insertRow(int at, const char *s, int len) {
	erow *rows = realloc(E.row, sizeof(erow) * (E.numrows + 1));
	if (rows == NULL) die("realloc");
	E.row = rows;

	char *chars = malloc(len + 1);
	if (chars == NULL) die("malloc");
	memcpy(chars, s, len);
	chars[len] = '\0';

	memmove(&E.row[at + 1], &E.row[at], sizeof(erow) * (E.numrows - at));
	E.row[at].size = len;
	E.row[at].chars = chars;
	E.numrows++;
}

/*
 * Inserisce len byte nella riga, in posizione at
 */
void rowInsert(erow *row, int at, const char *s, int len) {
	char *chars = realloc(row->chars, row->size + len + 1);
	if (chars == NULL) die("realloc");
	row->chars = chars;

	// +1 per spostare anche il terminatore
	memmove(&chars[at + len], &chars[at], row->size - at + 1);
	memcpy(&chars[at], s, len);
	row->size += len;
}

/*
 * Inserisce un char nella posizione del cursore
 */
void insertChar(char c) {
	if (E.numrows == 0) insertRow(0, "", 0);
	rowInsert(&E.row[E.cy], E.cx, &c, 1);
	E.cx++;
}

/*
 * Tasto Invio: divide la riga nella posizione del cursore
 */
void insertNewline() {
	if (E.numrows == 0) insertRow(0, "", 0);

	insertRow(E.cy + 1, &E.row[E.cy].chars[E.cx], E.row[E.cy].size - E.cx);

	erow *row = &E.row[E.cy];
	row->size = E.cx;
	row->chars[row->size] = '\0';

	E.cy++;
	E.cx = 0;
}

/*
 * Tasto Backspace: cancella il carattere prima del cursore
 * A inizio riga unisce la riga alla precedente
 */
void deleteChar() {
	if (E.numrows == 0 || (E.cx == 0 && E.cy == 0)) return;

	erow *row = &E.row[E.cy];

	if (E.cx > 0) {
		int start = E.cx - 1;
		while (start > 0 && IS_UTF8_CONT(row->chars[start])) start--;

		memmove(&row->chars[start], &row->chars[E.cx], row->size - E.cx + 1);
		row->size -= E.cx - start;
		E.cx = start;
	} else {
		erow *prev = &E.row[E.cy - 1];
		E.cx = prev->size;
		rowInsert(prev, prev->size, row->chars, row->size);

		free(row->chars);
		memmove(row, row + 1, sizeof(erow) * (E.numrows - E.cy - 1));
		E.numrows--;
		E.cy--;
	}
}

/*
 * Hard coding row for test 
 */
void editorOpen() {
	
	// La nostra stringa
	char *line  = "Hello";
	ssize_t linelen = 4;

	insertRow(0, line, linelen);
}

/*
* Init programma
* Calcolo dimensioni finestra terminale in proprietà globali
*/
void initEditor() {
	// Cursor position
	E.cx = 0;
	E.cy = 0;
	E.rowoff = 0;
	E.coloff = 0;
	E.numrows = 0;
	E.row = NULL;

	// Calcolo dimensioni finestra terminale in proprietà globali
	if (getWindowSize(&E.screencols, &E.screenrows) == -1) {
		die("getWindowSize");
	}
}

/*
 * Esegueuna append sul contenuto della struct aBuffer (append buffer)
 */
void aBufferAppend(struct aBuffer *ab, const char *s, int len) {

	char *new = realloc(ab->buffer, ab->len + len);

	if (new == NULL) {
		return;
	} 

	// Copiamo il contenuto di s in new
	memcpy(&new[ab->len], s, len);
	ab->buffer = new;
	ab->len += len; 
}

/*
 * Esegue una free() della struct aBuffer (append buffer)
 */
void aBufferFree(struct aBuffer *ab) {
	free(ab->buffer);
}

/*
 * Cerca il simbolo di chiusura di grassetto (len 2) o corsivo (len 1) a partire da i
 * Il contenuto dei blocchi di codice viene saltato
 */
int hasClosingStars(const erow *row, int i, int len) {
	while (i < row->size) {
		if (row->chars[i] == '`') {
			char *end = memchr(&row->chars[i + 1], '`', row->size - i - 1);
			if (end) i = end - row->chars;
			i++;
		} else if (row->chars[i] == '*') {
			int run = 0;
			while (i + run < row->size && row->chars[i + run] == '*') run++;

			// Tre asterischi chiudono sia il grassetto sia il corsivo
			if ((run == len || run == 3) && row->chars[i - 1] != ' ') return 1;
			i += run;
		} else {
			i++;
		}
	}
	return 0;
}

/*
 * Calcola lo stile di ogni byte della riga:
 * **grassetto**, *corsivo*, `codice`, > quote (a inizio riga)
 * Un simbolo senza chiusura resta testo normale
 */
void rowStyles(const erow *row, unsigned char *styles) {
	const char *s = row->chars;
	unsigned char current = 0;
	int i = 0;

	if (row->size > 0 && s[0] == '>') {
		current = STYLE_QUOTE;
		styles[i++] = STYLE_QUOTE | STYLE_MARKER;
	}

	while (i < row->size) {
		if (s[i] == '`') {
			char *end = memchr(&s[i + 1], '`', row->size - i - 1);
			if (end) {
				int close = end - s;
				memset(&styles[i], current | STYLE_CODE, close - i + 1);
				styles[i] |= STYLE_MARKER;
				styles[close] |= STYLE_MARKER;
				i = close + 1;
				continue;
			}
		} else if (s[i] == '*') {
			int len = (i + 1 < row->size && s[i + 1] == '*') ? 2 : 1;
			unsigned char style = (len == 2) ? STYLE_BOLD : STYLE_ITALIC;
			int marker = 0;

			if (current & style) {
				marker = s[i - 1] != ' ';
			} else if (i + len < row->size && s[i + len] != ' ') {
				// Un simbolo di apertura e' seguito dal testo, non da uno spazio
				int next = i + len;
				while (next < row->size && s[next] == '*') next++;
				marker = hasClosingStars(row, next, len);
			}

			memset(&styles[i], current | (marker ? style | STYLE_MARKER : 0), len);
			if (marker) current ^= style;
			i += len;
			continue;
		}
		styles[i++] = current;
	}
}

/*
 * Scrive le escape sequence che attivano lo stile
 */
void appendStyle(struct aBuffer *ab, unsigned char style) {
	aBufferAppend(ab, "\x1b[0m", 4); // reset dello stile precedente
	if (style & STYLE_BOLD) aBufferAppend(ab, "\x1b[1m", 4);
	if (style & STYLE_ITALIC) aBufferAppend(ab, "\x1b[3m", 4);
	if (style & STYLE_QUOTE) aBufferAppend(ab, "\x1b[32m", 5); // verde
	if (style & STYLE_CODE) aBufferAppend(ab, "\x1b[36m", 5); // ciano
	if (style & STYLE_MARKER) aBufferAppend(ab, "\x1b[2m", 4); // attenuato
}

/*
 * Disegna la parte visibile di una riga di testo con la sua formattazione
 */
void drawTextRow(struct aBuffer *ab, const erow *row) {
	if (row->size == 0) return;

	unsigned char *styles = malloc(row->size);
	if (styles == NULL) die("malloc");
	rowStyles(row, styles);

	unsigned char current = 0;
	int col = -1;
	for (int i = 0; i < row->size; i++) {
		if (!IS_UTF8_CONT(row->chars[i])) col++;
		if (col < E.coloff) continue;
		if (col >= E.coloff + E.screencols) break;

		if (styles[i] != current) {
			current = styles[i];
			appendStyle(ab, current);
		}
		aBufferAppend(ab, &row->chars[i], 1);
	}
	if (current) appendStyle(ab, 0);

	free(styles);
}

/*
 * Colonna sullo schermo del cursore: i caratteri UTF-8 occupano piu' byte ma una sola colonna
 */
int cursorColumn() {
	int col = 0;
	if (E.cy < E.numrows) {
		for (int i = 0; i < E.cx; i++) {
			if (!IS_UTF8_CONT(E.row[E.cy].chars[i])) col++;
		}
	}
	return col;
}

/*
 * Aggiorna la parte visibile del testo in modo che contenga il cursore
 */
void scroll() {
	int col = cursorColumn();

	if (E.cy < E.rowoff) E.rowoff = E.cy;
	if (E.cy >= E.rowoff + E.screenrows) E.rowoff = E.cy - E.screenrows + 1;
	if (col < E.coloff) E.coloff = col;
	if (col >= E.coloff + E.screencols) E.coloff = col - E.screencols + 1;
}

/* 
* Scrive un tilde, il char di a capo e il char di new line. 
* Per farlo utilizza la funzione write() direttamente sullo standard di output (terminale)
* Il numero esatto di scrittura e determinato dalla macro LENGHT_COLUMN_TILDE
*/
void drawRow(struct aBuffer *ab) {

	for (int y=0; y < E.screenrows; y++) {
		// Bug Fix: Arrivati all'ultima riga di terminale
		// pur di scrivere "\r\n" il programma crea una blank line di troppo
		
		if (y + E.rowoff >= E.numrows) {
			// aggiunto messaggio di benvenuto
			if (y == E.screenrows / 10) {
				char welcome[80];
				
				// Print
				int welcomelen = snprintf(welcome, sizeof(welcome), "TESTO - dario954 text editor --- version %s", TESTO_VERSION);

				if (welcomelen > E.screencols) {
					welcomelen = E.screencols;
				}

				// Center it
				int padding = (E.screencols - welcomelen) / 2;
				if (padding) {
					aBufferAppend(ab, "~", 1);
					padding--;
				}
				while (padding--) aBufferAppend(ab, " ", 1);


				aBufferAppend(ab, welcome, welcomelen);

			} else {
				aBufferAppend(ab, "~", 1);
			}

		} else {
			drawTextRow(ab, &E.row[y + E.rowoff]);
		}
		
		aBufferAppend(ab, "\x1b[K", 3);
		if (y < E.screenrows - 1) {
			aBufferAppend(ab, "\r\n", 2);
		}
	}
}


/*
* La prima operazione che effettua è una write, sul STDOUT_FILENO per pulire lo schermo
* la seconda operazione è un'altra write per posizionare il cursore a inizio schermo
* chiama drawRow() per disegnare i tildes
* riposiziona il cursore affianco il primo tilde
*/
void refreshScreen() {

	struct aBuffer ab = ABUFFER_INIT;

	scroll();

	aBufferAppend(&ab, "\x1b[?25l", 6); // nasconde il cursore
	aBufferAppend(&ab, "\x1b[H", 3); // sposta il cursore in alto a destra

	drawRow(&ab); // disegna le righe e welcome message
	
	char buf[32];
  	snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cy - E.rowoff + 1, cursorColumn() - E.coloff + 1); 
  	aBufferAppend(&ab, buf, strlen(buf));

	aBufferAppend(&ab, "\x1b[?25h", 6); // mostra il cursore

	write(STDOUT_FILENO, ab.buffer, ab.len); // unica write con tutto
	
	aBufferFree(&ab);
}


/*
 * Disattiva la Raw Mode
 * con tcsetattr ristabilisce la configurazione del I/O standard
 */
void disableRawMode() {
  
	// Set configurazione flag originale
	// Niente die() qui: siamo già dentro atexit, chiamare exit() di nuovo non è sicuro
	if(tcsetattr(STDIN_FILENO, TCSAFLUSH, &E.origin_raw) == -1) {
		perror("tcsetattr");
	}
}


/*
* Attiva la Raw Mode
* salva nello stack delle funzioni atexit la possibilià di disattivazione 
*/
void enableRawMode() {

	// Get configurazione originale nella struct globale
	if (tcgetattr(STDIN_FILENO, &E.origin_raw) == -1) {
		die("tcgetattr");
	}

	// Salvataggio funzione atexit
    atexit(disableRawMode);

	// Attivazione della raw mode
    struct termios raw = E.origin_raw;

    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
	raw.c_oflag &= ~(OPOST);
	raw.c_cflag |= (CS8);
	raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
	raw.c_cc[VMIN] = 0;
	raw.c_cc[VTIME] = 1;

	// Set della nuova configurazone su struct globale
	if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
		die("tcsetattr");
	}
}

/*
 * La funzione leggere un char
 */
int readKey() {
	int nread;
	char c = '\0';

	nread = read(STDIN_FILENO, &c, 1);
	if (nread == -1) {
		die("read");
	}

	if (c == '\x1b') {
		char seq[3];

		// read() restituisce 0 in caso di timeout (VMIN=0, VTIME=1): ESC premuto da solo
		if (read(STDIN_FILENO, &seq[0], 1) != 1) {
			return '\x1b';
		}

		if (read(STDIN_FILENO, &seq[1], 1) != 1) {
			return '\x1b';
		}

		if (seq[0] == '[') {
			if (seq[1] >= '0' && seq[1] <= '9') {
				
				if (read(STDIN_FILENO, &seq[2], 1) != 1) {
					return '\x1b';
				}

				if (seq[2] == '~') {
					switch (seq[1]) { 
						case '1': return HOME_KEY;
						case '3': return DEL_KEY;
						case '4': return END_KEY;
						case '5': return PAGE_UP;
						case '6': return PAGE_DOWN;
						case '7': return HOME_KEY;
						case '8': return END_KEY;
					}
				} else {
					// Sequenza piu' lunga (es. CTRL + freccia): va letta tutta,
					// altrimenti il resto finirebbe nel testo
					while (seq[2] < '@' || seq[2] > '~') {
						if (read(STDIN_FILENO, &seq[2], 1) != 1) break;
					}
				}
			} else {
				switch (seq[1]) {
					case 'A': return ARROW_UP;
					case 'B': return ARROW_DOWN;
					case 'C': return ARROW_RIGHT;
					case 'D': return ARROW_LEFT;
					case 'H': return HOME_KEY;
					case 'F': return END_KEY;
				}
			}
		} else if (seq[0] == 'O') {
      		switch (seq[1]) {
        		case 'H': return HOME_KEY;
        		case 'F': return END_KEY;
      		}
		}
		return '\x1b';

	} else {
		// unsigned: i byte UTF-8 non devono diventare negativi
		return (unsigned char)c;
	}
} 

/*
 * La funzione accetta un char e aggiorna la posizione del cursore nella struct globale 
 */
void moveCursor(int key) {
	if (E.numrows == 0) return;

	erow *row = &E.row[E.cy];

	switch (key) {
		// La riga 0 è in alto: salire significa diminuire cy
		// I controlli impediscono al cursore di uscire dal testo
		case ARROW_UP:
			if (E.cy > 0) E.cy--;
			break;
		case ARROW_LEFT:
			if (E.cx > 0) E.cx--;
			break;
		case ARROW_DOWN:
			if (E.cy < E.numrows - 1) E.cy++;
			break;
		case ARROW_RIGHT:
			if (E.cx < row->size) {
				E.cx++;
				while (E.cx < row->size && IS_UTF8_CONT(row->chars[E.cx])) E.cx++;
			}
			break;
	}

	// La nuova riga può essere più corta; il cursore non si ferma a metà di un carattere
	row = &E.row[E.cy];
	if (E.cx > row->size) E.cx = row->size;
	while (E.cx > 0 && IS_UTF8_CONT(row->chars[E.cx])) E.cx--;
}

/*
 * Lettura di un char e process delle special key
 */
void processReadKey() {

	// lettura del char
	int c = readKey();

	// process
	switch (c) {

		case PAGE_UP:
    	case PAGE_DOWN:
      		{
        	int times = E.screenrows;
        	while (times--)
          		moveCursor(c == PAGE_UP ? ARROW_UP : ARROW_DOWN);
      		}
      		break;

		// Home Page
		case HOME_KEY:
			E.cx = 0;
			break;

		// End Page
		case END_KEY:
			if (E.numrows > 0) E.cx = E.row[E.cy].size;
			break;
			
		// Cursor movement
		case ARROW_UP:
		case ARROW_RIGHT:
		case ARROW_DOWN:
		case ARROW_LEFT:
			moveCursor(c);
			break;

		case '\r':
			insertNewline();
			break;

		case BACKSPACE:
		case CTRL_KEY('h'):
			deleteChar();
			break;

		// Canc: equivale a Backspace dal carattere successivo
		case DEL_KEY:
			if (E.numrows == 0) break;
			if (E.cx < E.row[E.cy].size) {
				moveCursor(ARROW_RIGHT);
				deleteChar();
			} else if (E.cy < E.numrows - 1) {
				E.cy++;
				E.cx = 0;
				deleteChar();
			}
			break;
			
		// process: quit program
		case CTRL_KEY('q'):
			write(STDOUT_FILENO, "\x1b[2J", 4);
			write(STDOUT_FILENO, "\x1b[H", 3);
			
			// chiusare senza errori
			exit(0);
			break;

		// Testo: i caratteri di controllo vengono ignorati
		default:
			if (c >= 128 ? c < ARROW_LEFT : !iscntrl(c)) insertChar(c);
			break;
	}
}

/*
 * Main
 */
int main() {

	// Attivazione della Raw Mode
    enableRawMode();

	// Azioni eseguite al'avvio
	// 1. Calcolo dimensioni finestra terminale
	// 2. Setting coordinate cursore
	initEditor();
	editorOpen();
	
	// Main Loop
    while (1) {
		refreshScreen();
		processReadKey();
	}

    return 0; 
}