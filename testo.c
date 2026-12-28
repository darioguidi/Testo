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
	
	// Cursor position
	int cx;
	int cy;

	// Window size
	int screencols;
	int screenrows;

	// Terminal configuration
	struct termios origin_raw;
	
	// Row stored to be printed
	int numrows;
	erow row;
};
struct editorConfig E;

enum editorKey {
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
 * Hard coding row for test 
 */
void editorOpen() {
	
	// La nostra stringa
	char *line  = "Hello";
	ssize_t linelen = 4;

	E.row.size = linelen;
	E.row.chars = malloc(linelen+1);
	
	memcpy(E.row.chars, line, linelen);

	E.row.chars[linelen] = '\0';
	E.numrows = 1; 
}

/*
* Init programma
* Calcolo dimensioni finestra terminale in proprietà globali
*/
void initEditor() {
	// Cursor position
	E.cx = 0;
	E.cy = 0;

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
* Scrive un tilde, il char di a capo e il char di new line. 
* Per farlo utilizza la funzione write() direttamente sullo standard di output (terminale)
* Il numero esatto di scrittura e determinato dalla macro LENGHT_COLUMN_TILDE
*/
void drawRow(struct aBuffer *ab) {

	for (int y=0; y < E.screenrows; y++) {
		// Bug Fix: Arrivati all'ultima riga di terminale
		// pur di scrivere "\r\n" il programma crea una blank line di troppo
		
		if (y >= E.numrows) {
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
			int len = E.row.size;
			if (len > E.screencols) {
				len = E.screencols;
			}
			aBufferAppend(ab, E.row.chars, len);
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

	aBufferAppend(&ab, "\x1b[?25l", 6); // nasconde il cursore
	aBufferAppend(&ab, "\x1b[H", 3); // sposta il cursore in alto a destra

	drawRow(&ab); // disegna le righe e welcome message
	
	char buf[32];
  	snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cy + 1, E.cx + 1); 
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
					switch (seq[1]) {
						case 'A': return ARROW_UP;
						case 'B': return ARROW_DOWN;
						case 'C': return ARROW_RIGHT;
						case 'D': return ARROW_LEFT;
						case 'H': return HOME_KEY;
						case 'F': return END_KEY;
					}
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
		return c;
	}
} 

/*
 * La funzione accetta un char e aggiorna la posizione del cursore nella struct globale 
 */
void moveCursor(int key) {
	switch (key) {
		// La riga 0 è in alto: salire significa diminuire cy
		// I controlli impediscono al cursore di uscire dallo schermo
		case ARROW_UP:
			if (E.cy > 0) E.cy--;
			break;
		case ARROW_LEFT:
			if (E.cx > 0) E.cx--;
			break;
		case ARROW_DOWN:
			if (E.cy < E.screenrows - 1) E.cy++;
			break;
		case ARROW_RIGHT:
			if (E.cx < E.screencols - 1) E.cx++;
			break;
	}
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
			E.cx = E.screencols-1;
			break;
			
		// Cursor movement
		case ARROW_UP:
		case ARROW_RIGHT:
		case ARROW_DOWN:
		case ARROW_LEFT:
			moveCursor(c);
			break;
			
		// process: quit program
		case CTRL_KEY('q'):
			write(STDOUT_FILENO, "\x1b[2J", 4);
			write(STDOUT_FILENO, "\x1b[H", 3);
			
			// chiusare senza errori
			exit(0);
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