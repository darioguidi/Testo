#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <string.h>

// Stato originale del terminale: struct configurazione, dimensioni
struct editorConfig {

	int cx;
	int cy;

	int screencols;
	int screenrows;
	struct termios origin_raw;
};

struct editorConfig E;

// Append Buffer
struct aBuffer {
	char *buffer;
	int len;
};

#define TESTO_VERSION "0.0.1"
#define CTRL_KEY(k) ((k) & 0x1f)
#define ABUFFER_INIT {NULL, 0} // construtor for aBuffer type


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
* Init programma
* Calcolo dimensioni finestra terminale in proprietà globali
*/
void initEditor() {
	// Cursor position
	E.cx = 0;
	E.cy = 0;

	// Calcolo dimensioni finestra terminale in proprietà globali
	getWindowSize(&E.screencols, &E.screenrows);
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

	aBufferAppend(&ab, "\x1b[?25l", 6);
	aBufferAppend(&ab, "\x1b[H", 3);

	drawRow(&ab);
	
	char buf[32];
  	snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cy + 1, E.cx + 1);
  	aBufferAppend(&ab, buf, strlen(buf));
	
	aBufferAppend(&ab, "\x1b[H", 3);
	aBufferAppend(&ab, "\x1b[?25h", 6);

	write(STDOUT_FILENO, ab.buffer, ab.len);
	aBufferFree(&ab);
}


/*
 * In caso di qualsiasi errore si chiama questa funzione
 * esegue refresh dello screen e chiama la exit(1) cioè con errore, il programma viene interrotto
 */
void die(const char *s) {
	refreshScreen();
	perror(s);
	exit(1);
}

/*
 * Disattiva la Raw Mode
 * con tcsetattr ristabilisce la configurazione del I/O standard
 */
void disableRawMode() {
  
	// Set configurazione flag originale
	if(tcsetattr(STDIN_FILENO, TCSAFLUSH, &E.origin_raw) == -1) {
		die("tcsetattr");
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
char readKey() {
	int nread;
	char c = '\0';

	nread = read(STDIN_FILENO, &c, 1);
	if (nread == -1) {
		die("read");
	}

	return c;
} 

/*
 * La funzione accetta un char e aggiorna la posizione del cursore nella struct globale 
 */
void moveCursore(char key) {
	switch (key) {
		case 'w':
			E.cy++;
			break;
		case 'a':
			E.cx--;
			break;
		case 's':
			E.cy--;
			break;
		case 'd':
			E.cx++;
			break;
	}
}

/*
 * Lettura di un char e process delle special key
 */
void processReadKey() {

	// lettura del char
	char c = readKey();


	// process
	switch (c) {
		// Cursor movement
		case 'w':
		case 'a':
		case 's':
		case 'd':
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
	initEditor();
	
    while (1) {
		refreshScreen();
		processReadKey();
	}

    return 0; 
}