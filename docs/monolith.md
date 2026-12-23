# 1 Project Introduction
La realizzazione di questo paper risulta per me fondamentale: serve tanto a me quanto a chiunque altro sarà interessato a comprendere le logiche che vi sono dietro a Testo e a chi mai vorrà contribuire a portare avanti il progetto. Quello che segue rappresenta per me il primo documento di testo tecnico, nonché la prima volta che un mio progetto risulta avere un documento così profondo. Il nome che ho affidato a questo file è decisamente azzeccato: più che un semplice documento tecnico, rappresenta la traccia del mio passaggio.

## 1.1 What is Testo?
Prima ancora di addentrarci nelle logiche da implementare e nei temi da scoprire durante lo sviluppo, credo sia altrettanto fondamentale definire a parole quello che voglio che diventi **Testo**.

Da cosa nasce l'idea di **Testo**? In parole povere desideravo realizzare qualcosa di mio, essendo veramente stanco di consumare solo quello che mi veniva propinato. In particolare desideravo realizzare qualcosa di funzionale: tutti i progetti precedenti avevano come unico scopo la mia personale soddisfazione, mentre questo comprenderebbe un reale, seppur ormai replicato e superato, fine.

# 2 Requirements
Testo è scritto in C e utilizza solamente la libreria standard e le API POSIX: non ha dipendenze esterne da installare. Servono però alcune condizioni:

- **Un sistema Unix-like** (Linux, macOS oppure WSL su Windows). Librerie come `<termios.h>`, `<unistd.h>` e `<sys/ioctl.h>` esistono solo sui sistemi POSIX. Compilando direttamente da Windows (ad esempio da PowerShell con MinGW) si ottiene l'errore `fatal error: termios.h: No such file or directory`.
- **Un compilatore C** che supporti lo standard C99 (`gcc` oppure `clang`).
- **`make`** (opzionale), per usare il `Makefile` presente in repo.
- **Un terminale che supporti le sequenze di escape VT100/ANSI**, cioè praticamente qualsiasi terminale moderno.

Per compilare ed eseguire:

``` bash
make
./testo
```

Il `Makefile` compila con i flag `-Wall -Wextra -pedantic -std=c99`: i primi tre attivano quasi tutti i warning del compilatore, l'ultimo fissa lo standard del linguaggio a C99.

# 3 Development
## 3.1 Why Enter the Raw Mode
Il primo tema che mi sono ritrovato a studiare durante lo sviluppo è quello inerente alle modalità presenti nel terminale. Dobbiamo quindi affrontare il primo elefante in questo negozio di porcellana, ovvero comprendere cosa sia la **Raw Mode**.

Per riuscire in questo, trovo molto utile impegnarmi a comprendere *tutte* le modalità descrivibili in terminale. Parliamo dunque della **Cooked Mode** e della **Raw Mode**.

Normalmente tra la keyboard ed il PC è presente un componente del kernel chiamato **Line Discipline**. Esso trattiene tutti gli input forniti da keyboard, presenti come byte, in un buffer e permette una serie di cose: in particolare mostra a schermo i byte nel loro corrispettivo *char*, permette di spostarsi avanti e indietro con le freccette e di cancellare con *backspace* questi byte dal buffer.

La **Cooked Mode** ha questo componente attivato, mentre la **Raw Mode** lo disattiva. Con le informazioni raccolte possiamo quindi descrivere e dedurre una serie di comportamenti che, per raggiungere il nostro fine, ovvero realizzare un text editor in bash, risulta di fondamentale importanza identificare.

La **Cooked Mode** ha la particolarità di raccogliere gli input da keyboard, mostrarli a schermo nel loro corrispettivo *char* e aspettare il comando *Enter* per eseguire quanto scritto. Le combinazioni di tasti CTRL+? hanno un loro significato, come CTRL+C (kill del processo) e CTRL+Z (sospensione del processo). L'invio a capo viene tradotto come `\r\n`, andando a capo e a inizio riga.

D'altra parte la **Raw Mode** si comporta in modo del tutto differente. Innanzitutto questa legge gli input nel momento in cui vengono inseriti e non aspetta l'invio da parte dell'utente. Le combinazioni CTRL+? vengono lette come byte. L'invio a capo viene letto come `\r` (il byte `13`), senza nessuna traduzione in `\n`.

Ora che si è capito esattamente cosa sia la Raw Mode possiamo rispondere alla domanda posta come titolo. Dobbiamo necessariamente entrare in questa modalità proprio per simulare il comportamento di un normale text editor: abbiamo bisogno di una lettura immediata dei char di input e non di attendere un dato input per la lettura del terminale.

## 3.2 How to Enter the Raw Mode
Come possiamo replicare questa modalità? Prima ancora di capire il come, illustro gli strumenti che abbiamo a disposizione per manipolare il terminale. I primi strumenti arrivano dalla libreria:

``` c
#include <termios.h>
```

Questa libreria fornisce in particolare una `struct` che permette di manipolare la configurazione del terminale, mediante l'attivazione di alcuni flag. Per prima cosa abbiamo definito una struct globale per mantenere lo stato originale del terminale.

``` c
struct termios origin_raw;
```

Il ragionamento è semplice: definire le logiche di attivazione e disattivazione della **Raw Mode**. Per fare questo abbiamo definito due metodi: `enableRawMode` e `disableRawMode`.

### Enable Raw Mode
Il metodo `enableRawMode` utilizza un metodo proveniente da un'altra libreria:

``` c
void enableRawMode() {
	if (tcgetattr(STDIN_FILENO, &origin_raw) == -1) {
		die("tcgetattr");
	}
	atexit(disableRawMode);
	...
}
```

### What is the function `tcgetattr()`
Il metodo introdotto è `tcgetattr()` della libreria `termios.h`. Questo permette di copiare la configurazione di default del terminale, composta da diversi flag, relativa allo standard input `STDIN_FILENO`, nella struct termios definita a livello globale. Ora abbiamo un "backup" della situazione di partenza.

### What is the function `exit()`
La funzione `exit()` fa parte della seguente libreria:

``` c
#include <stdlib.h>
```

Questa interrompe l'esecuzione del programma in qualsiasi punto del programma in cui esso si trovi. La firma è la seguente:

``` c
void exit(int status);
```

La funzione accetta due stati:
- `EXIT_SUCCESS`, che corrisponde a `0`, indica che il programma si conclude senza errori.
- `EXIT_FAILURE`, che corrisponde solitamente a `1`, indica che il programma si conclude con errori.

Va specificato che la funzione `exit()` non conclude l'esecuzione del programma in maniera brusca, ma effettua un **clean-up**:
- **Esegue tutte le funzioni registrate con `atexit()`**: vengono eseguite tutte le funzioni registrate. Noi abbiamo già registrato la funzione di disattivazione della raw mode.
- **Svuota i buffer di I/O**
- **Chiude tutti gli stream di file aperti**
- **Rimuove i file temporanei**: rimozione di tutti i file creati con la funzione `tmpfile()`.

### What is the function `atexit()`
Anche `atexit()` fa parte di `<stdlib.h>`. Serve a registrare una funzione che verrà eseguita automaticamente quando il programma termina, sia con `exit()` sia con il `return` del `main`:

``` c
int atexit(void (*function)(void));
```

Accetta un puntatore a una funzione che non prende parametri e non restituisce nulla, come `disableRawMode`. Se vengono registrate più funzioni, sono eseguite in ordine inverso rispetto alla registrazione. Grazie a questa chiamata non dobbiamo ricordarci di disattivare la raw mode in ogni punto in cui il programma può terminare: qualunque sia l'uscita, il terminale viene restituito all'utente così come lo avevamo trovato.

### Error Handling
Il metodo `tcgetattr()` in caso di errore restituisce `-1`. Ho creato un metodo di utility `die()` che, una volta invocato, deve fare il refresh dello schermo e invocare la `exit(1)`.

``` c
void refreshScreen() {
    write(STDOUT_FILENO, "\x1b[2J", 4); // Invia la sequenza di escape ANSI (4 byte) per cancellare tutto il contenuto visibile dello schermo (terminale)
    write(STDOUT_FILENO, "\x1b[H", 3);  // Invia la sequenza di escape ANSI (3 byte) per riposizionare il cursore in alto a sinistra (riga 1, colonna 1)
}

void die(const char *s) {
	refreshScreen();
	perror(s);
	exit(1);
}
```

**Aggiornamento.** Più avanti `refreshScreen()` è diventata la funzione che ridisegna l'intero schermo (tilde, messaggio di benvenuto, cursore: vedi 3.9). Se `die()` continuasse a chiamarla, ridisegnerebbe l'editor proprio mentre il programma sta morendo, e il messaggio d'errore finirebbe in mezzo alle tilde. Per questo ora `die()` pulisce lo schermo da sola:

``` c
void die(const char *s) {
	write(STDOUT_FILENO, "\x1b[2J", 4); // pulisce lo schermo
	write(STDOUT_FILENO, "\x1b[H", 3);  // cursore in alto a sinistra

	perror(s);
	exit(1);
}
```

### What is the function `perror()`
La funzione `perror()` fa parte di `<stdio.h>` e stampa un messaggio di errore leggibile:

``` c
void perror(const char *s);
```

Quasi tutte le funzioni di sistema, quando falliscono, salvano un codice di errore in una variabile globale chiamata `errno` (definita in `<errno.h>`). `perror()` stampa la stringa `s`, seguita da `: ` e dalla descrizione testuale di quel codice. Ad esempio `die("tcgetattr")` può produrre:

```
tcgetattr: Inappropriate ioctl for device
```

Questo errore compare, ad esempio, se lo standard input non è un terminale (come lanciando `./testo < file.txt`). Passare il nome della funzione che ha fallito rende immediato capire dove si è rotto qualcosa.

### Terminal Configuration
In realtà attivare la **Raw Mode** consiste nella manipolazione di tutti quei flag di configurazione presenti nella struct termios. Creiamo una struct partendo da quella globale:

``` c
struct termios raw = origin_raw;

raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
raw.c_oflag &= ~(OPOST);
raw.c_cflag |= (CS8);
raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
raw.c_cc[VMIN] = 0;
raw.c_cc[VTIME] = 1;
```

### What do the flags mean
La struct `termios` raccoglie la configurazione in quattro campi principali, ognuno dei quali è una **bitmask**: un intero in cui ogni bit accende o spegne una funzionalità. Le due operazioni usate sono:

- `campo &= ~(FLAG_A | FLAG_B)`: `|` unisce i flag in una sola maschera, `~` la inverte, e l'`&` **spegne** solo quei bit lasciando intatti tutti gli altri.
- `campo |= (FLAG)`: **accende** quel bit.

| Campo | Flag | Cosa fa normalmente | Perché lo modifichiamo |
|---|---|---|---|
| `c_iflag` (input) | `IXON` | `Ctrl+S` blocca l'output e `Ctrl+Q` lo riprende (*flow control*) | Spento: altrimenti `Ctrl+Q`, che usiamo per uscire, non arriverebbe mai al programma |
| `c_iflag` | `ICRNL` | Traduce il `\r` in ingresso in `\n` | Spento: vogliamo leggere i byte così come sono (`Invio` e `Ctrl+M` arrivano come `13`) |
| `c_iflag` | `BRKINT` | Una condizione di *break* invia il segnale `SIGINT` al programma | Spento (convenzione storica della raw mode) |
| `c_iflag` | `INPCK` | Attiva il controllo di parità sull'input | Spento (non si applica ai terminali moderni) |
| `c_iflag` | `ISTRIP` | Azzera l'ottavo bit di ogni byte letto | Spento: non vogliamo perdere informazioni |
| `c_oflag` (output) | `OPOST` | Post-elaborazione dell'output, in particolare traduce `\n` in `\r\n` | Spento: per questo nel codice scriviamo sempre `\r\n` esplicitamente |
| `c_cflag` (control) | `CS8` | Imposta la dimensione del carattere a 8 bit | **Acceso** (è una maschera, non un flag da spegnere) |
| `c_lflag` (local) | `ECHO` | Stampa a schermo ogni tasto premuto | Spento: sarà l'editor a decidere cosa mostrare |
| `c_lflag` | `ICANON` | Modalità canonica: l'input arriva riga per riga, dopo `Invio` | Spento: è il cuore della raw mode, leggiamo byte per byte |
| `c_lflag` | `ISIG` | `Ctrl+C` e `Ctrl+Z` inviano i segnali di terminazione e sospensione | Spento: anche queste combinazioni diventano semplici byte |
| `c_lflag` | `IEXTEN` | `Ctrl+V` attende un carattere da inserire letteralmente | Spento |

L'array `c_cc` (*control characters*) contiene invece dei valori numerici:

- `VMIN = 0`: il numero minimo di byte che `read()` deve ricevere prima di restituire il controllo. Con `0`, `read()` può tornare anche senza aver letto nulla.
- `VTIME = 1`: il tempo massimo di attesa di `read()`, espresso in decimi di secondo. Con `1`, se entro 100 ms non viene premuto nessun tasto, `read()` restituisce `0`.

Insieme, questi due valori fanno sì che il programma non resti bloccato per sempre in attesa di un tasto. Il loro effetto torna fondamentale nella lettura delle frecce (vedi 3.11).

### What is the function `tcsetattr()`
Abbiamo bisogno ora di applicare questo set di flag, dunque questa configurazione, al terminale. La funzione `tcsetattr()` della libreria `termios.h` fa proprio questo:

``` c
if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
	die("tcsetattr");
}
```

### Disable Raw Mode
Per disattivare la raw mode abbiamo dunque bisogno di ripristinare la configurazione di partenza del terminale:

``` c
void disableRawMode() {
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &origin_raw) == -1) {
		die("tcsetattr");
	}
}
```

Il parametro `TCSAFLUSH` indica quando applicare la nuova configurazione: dopo che tutto l'output in sospeso è stato scritto, scartando l'input non ancora letto. Così eventuali tasti premuti mentre il programma si chiudeva non finiscono nella shell.

**Aggiornamento.** `disableRawMode()` viene eseguita da `atexit()`, cioè mentre il programma è già in fase di uscita. Se qui chiamassimo `die()`, che a sua volta chiama `exit()`, avremmo un `exit()` dentro un `exit()`: un comportamento non definito dallo standard C. Nella versione attuale, in caso di errore, ci limitiamo a stampare il messaggio:

``` c
void disableRawMode() {
	if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &E.origin_raw) == -1) {
		perror("tcsetattr");
	}
}
```

Nota: `origin_raw` ora vive dentro la struct globale `E` (vedi 3.6), per questo scriviamo `E.origin_raw`.

## 3.3 Writing Text Logic
Ora possiamo ragionare su come implementare tutta la logica che vi è dietro la scrittura all'interno del text editor.

``` c
int main() {

    enableRawMode();

	while (1) {
		refreshScreen();
		processReadKey();
	}

    return 0;
}
```

Serve creare una funzione che si occupi dell'acquisizione del char passato in input e della gestione delle varie *special key* (quali tutte le combinazioni formate da CTRL+K). Questa è formata da due parti: acquisizione dell'input e gestione delle varie casistiche.

``` c
#define CTRL_KEY(k) ((k) & 0x1f)

char readKey() {
	int nread;
	char c = '\0';

	nread = read(STDIN_FILENO, &c, 1);
	if (nread == -1) {
		die("read");
	}

	return c;
}

void processReadKey() {
	char c = readKey();

	switch (c) {
		case CTRL_KEY('q'):
			write(STDOUT_FILENO, "\x1b[2J", 4);
			write(STDOUT_FILENO, "\x1b[H", 3);
			exit(0);
			break;
	}
}
```

### What is the function `read()`
Si tratta di una funzione appartenente alla libreria `<unistd.h>` che permette la lettura di byte e il loro salvataggio in un buffer di memoria.

``` c
ssize_t read(int fd, void *buf, size_t count);
```

- `fd`: indica il file descriptor dal quale leggere; in questo caso passiamo `STDIN_FILENO`, che vale `0` e rappresenta lo standard input da tastiera.
- `*buf`: è il puntatore all'area di memoria dove verranno salvati i byte.
- `count`: indica il numero massimo di byte da salvare in una singola chiamata. Per rappresentare un char basta 1 byte.
- return `ssize_t`: ritorna il numero di byte letti.

### What is the function `write()`
Si tratta di una funzione appartenente alla libreria `<unistd.h>` che permette la scrittura di byte. Segue la firma della funzione:

``` c
ssize_t write(int fileDescriptor, const void *buffer, size_t bytesToWrite);
```

- `fileDescriptor`: indica il file descriptor sul quale scrivere; in questo caso passiamo `STDOUT_FILENO`, che vale `1` e rappresenta lo standard output (lo schermo del terminale). Questo `int` viene anche restituito dalla funzione `open()` quando vogliamo aprireun file locale.
- `*buffer`: è il puntatore all'area di memoria dove sono salvati i byte da scrivere.
- `bytesToWrite`: indica il numero massimo di byte da scrivere in una singola chiamata. Per rappresentare un char basta 1 byte.
- return `ssize_t`: ritorna il numero di byte scritti.

### Why `read()` can return `0`
Per come abbiamo configurato `VMIN` e `VTIME`, `read()` ha tre possibili esiti:

- `1`: è stato letto un byte, cioè un tasto premuto.
- `0`: sono passati 100 ms senza che arrivasse nulla. Non è un errore: `c` resta `'\0'`, `processReadKey()` non fa niente e il ciclo del `main` ricomincia.
- `-1`: errore vero, quindi chiamiamo `die("read")`.

### The macro `CTRL_KEY()`
Quando premiamo `Ctrl` insieme a una lettera, il terminale invia il codice di quella lettera con i **bit 5, 6 e 7 azzerati**. Basta quindi un `&` con `0x1f` (in binario `0001 1111`), che tiene solo i 5 bit più bassi:

```
'q'          = 0x71 = 0111 0001
0x1f         =        0001 1111
-------------------------------- &
CTRL_KEY('q') = 0x11 = 0001 0001  →  17
```

Il valore `17` è proprio il byte che arriva quando premiamo `Ctrl+Q`. Con la macro possiamo scrivere `case CTRL_KEY('q'):` invece di un poco leggibile `case 17:`.

## 3.4 Escape Sequences
Prima di andare avanti serve capire come si "comanda" un terminale. Il terminale riceve solamente byte: se gli inviamo `ciao` scrive "ciao". Esistono però sequenze speciali che il terminale **interpreta come comandi** invece di stamparle: le **escape sequence**.

Iniziano tutte con il byte `27`, il carattere *Escape*, che in C scriviamo `\x1b` (27 in esadecimale). Quelle che usiamo sono seguite da `[` e prendono il nome di *Control Sequence*: dopo la `[` possono esserci dei parametri numerici, e la sequenza si chiude sempre con una lettera che indica il comando.

| Sequenza | Byte | Cosa fa |
|---|---|---|
| `\x1b[2J` | 4 | Cancella l'intero schermo (`J` = *Erase in Display*, `2` = tutto lo schermo) |
| `\x1b[K` | 3 | Cancella dalla posizione del cursore fino a fine riga (`K` = *Erase in Line*) |
| `\x1b[H` | 3 | Sposta il cursore in alto a sinistra (`H` = *Cursor Position*, senza parametri vale `1;1`) |
| `\x1b[12;5H` | variabile | Sposta il cursore alla riga 12, colonna 5. Le coordinate partono da **1**, non da 0 |
| `\x1b[999C` | 6 | Sposta il cursore a destra di 999 colonne (`C` = *Cursor Forward*), fermandosi al bordo |
| `\x1b[999B` | 6 | Sposta il cursore in basso di 999 righe (`B` = *Cursor Down*), fermandosi al bordo |
| `\x1b[6n` | 4 | Chiede al terminale la posizione del cursore (*Device Status Report*) |
| `\x1b[?25l` | 6 | Nasconde il cursore |
| `\x1b[?25h` | 6 | Mostra il cursore |

Il numero di byte va contato con attenzione, perché è il terzo argomento della `write()`: `\x1b` è un solo byte, quindi `\x1b[2J` è lungo 4.

Il meccanismo funziona anche in direzione opposta: alcuni tasti, come le freccette, non hanno un byte proprio e il terminale li invia al programma come escape sequence (vedi 3.11).

## 3.5 Draw Tildes
Come in `vim`, vogliamo che ogni riga vuota dello schermo inizi con una `~`. La prima versione scriveva un numero fisso di righe, deciso da una costante:

``` c 
/* 
* Scrive un tilde, il char di a capo e il char di new line. 
* Per farlo utilizza la funzione write() direttamente sullo standard di output (terminale)
* Il numero esatto di scrittura e determinato dalla macro LENGHT_COLUMN_TILDE
*/
void drawRow() {
	for (int y=0; y < LENGHT_COLUMN_TILDE; y++) {
		write(STDOUT_FILENO, "~\r\n", 3);
	}
}
```

Ogni riga è composta da 3 byte: la `~`, il `\r` che riporta il cursore a inizio riga e il `\n` che lo porta alla riga successiva. Servono entrambi perché abbiamo spento `OPOST`, quindi il terminale non aggiunge più il `\r` da solo.

Questa versione ha due limiti, risolti nelle sezioni seguenti:
- il numero di righe è fisso, mentre dovrebbe dipendere dall'altezza reale della finestra (3.6);
- fa una `write()` per ogni riga, e questo causa uno sfarfallio dello schermo (3.9).

## 3.6 Measure Window Size
Per misurare le dimensioni della finestra da terminale ricorreremo ad alcune funzioni contenute nella seguente libreria:

``` c
#include <sys/ioctl.h>
```

### Global State
Le dimensioni della finestra servono in più funzioni (`drawRow()`, `moveCursor()`, ...), quindi le salviamo in uno stato globale. Invece di avere tante variabili globali sparse, le raccogliamo in un'unica struct, `editorConfig`, di cui esiste una sola istanza chiamata `E`. Anche `origin_raw`, che prima era una variabile globale a sé, è stata spostata qui dentro:

``` c
struct editorConfig {
	int screencols;
	int screenrows;
	struct termios origin_raw;
};

struct editorConfig E;
```

Più avanti la struct si arricchirà con la posizione del cursore (vedi 3.11).

### struct `winsize`
Si tratta di una struttura in grado di salvare al suo interno le dimensioni di una determinata finestra. Essa sarebbe: 

``` c 
struct winsize {
    unsigned short ws_row;    /* rows, in characters */
    unsigned short ws_col;    /* columns, in characters */
    unsigned short ws_xpixel; /* horizontal size, pixels (unused/0 in most terminals) */
    unsigned short ws_ypixel; /* vertical size, pixels (unused/0 in most terminals) */
};
```

### What is the function `ioctl()`
Si tratta della funzione in grado di salvare le dimensioni correnti della finestra del terminale (righe, colonne e pixel) all'interno di una struttura dati struct winsize, interrogando direttamente il driver del terminale nel kernel tramite la richiesta `TIOCGWINSZ` (Terminal Input Output Control Get Window Size).

``` c 
int ioctl(int fileDescriptor, unsigned long request, ...); 
```

- `fileDescriptor`: il terminale da interrogare, nel nostro caso `STDOUT_FILENO`.
- `request`: il tipo di richiesta, nel nostro caso `TIOCGWINSZ`.
- `...`: il terzo argomento dipende dalla richiesta. Per `TIOCGWINSZ` è un **puntatore** a una `struct winsize` (`&ws`), che `ioctl()` riempie con le dimensioni.
- return `int`: `0` in caso di successo, `-1` in caso di errore.

### The function `getWindowSize()`
La funzione riceve due puntatori e scrive le dimensioni direttamente nelle variabili a cui puntano. È il modo con cui in C una funzione "restituisce" più di un valore, lasciando libero il valore di ritorno per segnalare successo (`0`) o errore (`-1`):

``` c
int getWindowSize(int *cols, int *rows) {
	struct winsize ws;

	if ( (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) || (ws.ws_col == 0) ) {
		// ioctl() non ha funzionato: proviamo la "hard way" (vedi 3.7)
		if (write(STDOUT_FILENO, "\x1b[999C\x1b[999B", 12) != 12) return -1;
		return getCursorPosition(rows, cols);
	} else {
		*cols = ws.ws_col;
		*rows = ws.ws_row;
		return 0;
	}
}
```

Il controllo `ws.ws_col == 0` copre i casi in cui `ioctl()` dice di aver avuto successo ma restituisce comunque una finestra larga zero colonne.

### The function `initEditor()`
Per non sporcare il `main`, tutto ciò che va preparato all'avvio è raccolto in `initEditor()`, chiamata subito dopo `enableRawMode()`:

``` c
void initEditor() {
	E.cx = 0;
	E.cy = 0;

	if (getWindowSize(&E.screencols, &E.screenrows) == -1) {
		die("getWindowSize");
	}
}
```

Passiamo a `getWindowSize()` gli indirizzi dei campi della struct globale (`&E.screencols`), così le dimensioni finiscono direttamente lì. Se non riusciamo a misurare la finestra, non ha senso proseguire, quindi chiamiamo `die()`.

## 3.7 The Hard Way To Mesure Windows Size
Il problema che emerge è quello per cui, seppur fighissima, la funzione `ioctl()` potrebbe non funzionare su tutti i sistemi. Quindi, la *hard way* consiste in un calcolo esatto mediante il movimento del cursore delle righe e delle colonne.

L'idea si divide in due passi:

1. **Portare il cursore nell'angolo in basso a destra.** Inviamo `\x1b[999C` (999 colonne a destra) e `\x1b[999B` (999 righe in basso). Il terminale non fa mai uscire il cursore dallo schermo, quindi lo ferma all'ultima colonna e all'ultima riga. Usiamo `C` e `B` invece di `\x1b[999;999H` perché il comportamento di `H` con coordinate fuori dallo schermo non è garantito, mentre `C` e `B` sono documentate per fermarsi al bordo.
2. **Chiedere al terminale dove si trova il cursore.** La sua posizione coincide con le dimensioni della finestra.

Il secondo passo è svolto da `getCursorPosition()`:

``` c
int getCursorPosition(int *rows, int *cols) {
	char buf[32];
	unsigned int i = 0;

	// Chiediamo la posizione del cursore
	if (write(STDOUT_FILENO, "\x1b[6n", 4) != 4) return -1;

	// Leggiamo la risposta byte per byte, fino alla 'R' finale
	while (i < sizeof(buf) - 1) {
		if (read(STDIN_FILENO, &buf[i], 1) != 1) break;
		if (buf[i] == 'R') break;
		i++;
	}
	buf[i] = '\0';

	// La risposta deve iniziare con "\x1b["
	if (buf[0] != '\x1b' || buf[1] != '[') return -1;
	// Estraiamo i due numeri
	if (sscanf(&buf[2], "%d;%d", rows, cols) != 2) return -1;

	return 0;
}
```

La sequenza `\x1b[6n` fa sì che il terminale **risponda scrivendo sullo standard input**, come se l'utente avesse digitato la risposta. La risposta ha la forma `\x1b[24;80R`, cioè riga 24 e colonna 80. Per questo la leggiamo con `read()` da `STDIN_FILENO`:

- leggiamo un byte alla volta finché non troviamo la `R` che chiude la risposta, oppure finché il buffer non è pieno (`sizeof(buf) - 1`, lasciando un posto libero);
- al posto della `R` mettiamo `'\0'`, il terminatore che trasforma il buffer in una stringa C valida;
- controlliamo che la risposta inizi davvero con `\x1b[`;
- passiamo a `sscanf()` la stringa a partire dal terzo carattere (`&buf[2]`), cioè `24;80`.

Per provare questa strada anche su un sistema dove `ioctl()` funziona, basta forzare temporaneamente la condizione con `if (1 || ioctl(...) == -1 ...)`.

### What is the function `sscanf()`
`sscanf()` fa parte di `<stdio.h>` ed è la "sorella" di `scanf()`: invece di leggere dalla tastiera, legge da una stringa.

``` c
int sscanf(const char *str, const char *format, ...);
```

- `str`: la stringa da analizzare, nel nostro caso `"24;80"`.
- `format`: lo schema che la stringa deve rispettare. `"%d;%d"` significa: un intero, un punto e virgola, un altro intero.
- `...`: i puntatori dove salvare i valori trovati, nel nostro caso `rows` e `cols`.
- return `int`: il numero di valori letti con successo. Se non è `2`, la risposta non era nel formato atteso.

## 3.8 Last Line Bug
Il bug che introdotto riguarda la scrittura dei tilde in terminale. Il ciclo opera sull'intero ammontare di righe disponibili. Una volt arrivati all'ultima riga, quello che viene stampato rimane sempre `~\r\n`, dunque pur di eseguire tutti i comandi, il programma creava una new blank line di troppo. Ora questa fa eccezione.

Il `\n` scritto sull'ultima riga costringe il terminale a far scorrere tutto il contenuto verso l'alto di una riga, e così la prima tilde sparisce. La soluzione è scrivere `\r\n` su tutte le righe tranne l'ultima:

``` c
for (int y = 0; y < E.screenrows; y++) {
	aBufferAppend(ab, "~", 1);

	if (y < E.screenrows - 1) {
		aBufferAppend(ab, "\r\n", 2);
	}
}
```

## 3.9 Append buffer
Creiamo un Append Buffer per evitare di fare un numero spopositato di `write()` ad ogni refresh della finestra: questo potrebbe causare un effetto strano dovuto alle pause tra l'esecuzione di queste. Creiamo una unica grande `write()`. Per farlo salviamo tutto ciò che è necessario scrivere in una unica `write()`. In particolare torna utile per le write fatte per i tilde:

``` c 
struct aBuffer {
	char *buffer;
	int len;
};
```

Definiziamo anche un append buffer da usare di default che sarà vuoto:
``` c
#define ABUFFER_INIT {NULL, 0}
```

Realiziamo poi la funzione in grado di riempire il contenuto del nostro buffer.
``` c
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
```

### What is the function `memcpy()` 
In questa funzione vediamo essere usata una funzione di libreria (`stdlib.h`) chiamata `memcpy` che ha come scopo quello di copiare il contenuto in byte, da una posizione di memoria all'altra. Di seuito la definizione della funzione:
``` c
void *memcpy(void *dest_str, const void * src_str, size_t n)
``` 
- dest_str = il puntatore che identifica l'array dove verranno salvati i dati
- src_str = il puntatore che identifica l'array da cui verrano presi i dati
- n = numero di bytes da copiare

Nel nostro caso la destinazione è `&new[ab->len]`, cioè l'indirizzo del primo byte libero subito dopo il contenuto già presente: così il nuovo testo viene accodato e non sovrascrive quello vecchio.

### What is the function `realloc()`
`realloc()` fa parte di `<stdlib.h>` e cambia la dimensione di un blocco di memoria allocato dinamicamente:

``` c
void *realloc(void *ptr, size_t size);
```

- `ptr`: il blocco attuale. Se è `NULL`, `realloc()` si comporta come `malloc()` e alloca un blocco nuovo. È per questo che `ABUFFER_INIT` può partire da `{NULL, 0}`.
- `size`: la nuova dimensione totale, nel nostro caso `ab->len + len`.
- return `void *`: il puntatore al blocco ridimensionato. **Può essere diverso da `ptr`**, perché se non c'è spazio per allargare il blocco sul posto, `realloc()` ne crea uno nuovo altrove, copia il contenuto e libera il vecchio.

In caso di errore `realloc()` restituisce `NULL` e **il vecchio blocco resta valido**. Per questo salviamo il risultato in `new` e lo assegniamo ad `ab->buffer` solo dopo aver controllato che non sia `NULL`: scrivendo direttamente `ab->buffer = realloc(ab->buffer, ...)` perderemmo l'unico riferimento al vecchio blocco, senza più poterlo liberare (*memory leak*).

### Free the buffer
Tutto ciò che viene allocato con `realloc()` va liberato quando non serve più. La funzione `aBufferFree()` lo fa con `free()`:

``` c
void aBufferFree(struct aBuffer *ab) {
	free(ab->buffer);
}
```

### Using the buffer in `refreshScreen()`
Con l'append buffer `refreshScreen()` cambia ruolo: non scrive più direttamente sul terminale, ma costruisce in memoria l'intero fotogramma e lo invia con **una sola** `write()`. Anche `drawRow()` ora riceve il buffer e ci accoda le righe invece di scriverle:

``` c
void refreshScreen() {
	struct aBuffer ab = ABUFFER_INIT;

	aBufferAppend(&ab, "\x1b[?25l", 6); // nasconde il cursore
	aBufferAppend(&ab, "\x1b[H", 3);    // cursore in alto a sinistra

	drawRow(&ab);                        // tilde e messaggio di benvenuto

	// posiziona il cursore (vedi 3.11)
	char buf[32];
	snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cy + 1, E.cx + 1);
	aBufferAppend(&ab, buf, strlen(buf));

	aBufferAppend(&ab, "\x1b[?25h", 6); // mostra il cursore

	write(STDOUT_FILENO, ab.buffer, ab.len); // unica write con tutto
	aBufferFree(&ab);
}
```

Rispetto alla prima versione ci sono altri due accorgimenti contro lo sfarfallio:

- **Il cursore viene nascosto durante il disegno** (`\x1b[?25l`) e mostrato solo alla fine (`\x1b[?25h`). Altrimenti per un istante lo vedremmo saltare per lo schermo mentre il terminale elabora il buffer.
- **Non cancelliamo più tutto lo schermo** con `\x1b[2J` a ogni refresh. Ripartiamo dall'alto con `\x1b[H` e ridisegniamo sopra al contenuto precedente; in `drawRow()`, dopo ogni riga, `\x1b[K` cancella soltanto ciò che resta fino a fine riga. Così lo schermo non diventa mai, nemmeno per un istante, completamente vuoto.

## 3.10 Welcome Message
Abbiamo aggiunto alla funzione `drawTilde()` la possibilità di stampare anche un messaggio di benvenuto (welcome message). 
Per farlo ho allocato uno pazio di memoria per salvare questo messaggio:
``` c
char welcome[80];
```

Dopo di che ho recuperato la lunghezza effettiva diquesto messaggio, utilizzando la funzione `snprintf()`:
``` c
int welcomelen = snprintf(welcome, sizeof(welcome), "TESTO - dario954 text editor --- version %s", TESTO_VERSION);
```

### What is the functon `snprintf()`
Si tratta di una funzione della libreria `<stdio.h>` la quale serve per stampare una specifica stringa fino ad una data lunghezza. La definizione è la seguente:

```c
int snprintf ( char * s, size_t n, const char * format, ... );
```
- `s` : Puntatore a dove è salvato il contenuto della stringa
- `n` : la dimensione massima del buffer `s`, terminatore `'\0'` compreso. `snprintf()` non scrive mai più di `n` byte, quindi non può sforare la memoria a disposizione. Per questo passiamo `sizeof(welcome)`.
- `format` : la stringa di formato, come in `printf()`. `%s` viene sostituito dalla stringa passata dopo, `%d` da un intero.
- `...` : i valori da inserire al posto dei segnaposto, nel nostro caso `TESTO_VERSION`.
- return `int` : la lunghezza della stringa **che avrebbe scritto** se lo spazio fosse stato sufficiente, senza contare il `'\0'`. Se il valore restituito è maggiore o uguale a `n`, la stringa è stata troncata.

La versione è definita con una macro in cima al file, così da poterla aggiornare in un solo punto:

``` c
#define TESTO_VERSION "0.0.1"
```

### Centering the message
Il messaggio viene stampato su una sola riga, a circa un decimo dell'altezza dello schermo (`y == E.screenrows / 10`) e centrato orizzontalmente:

``` c
if (y == E.screenrows / 10) {
	char welcome[80];
	int welcomelen = snprintf(welcome, sizeof(welcome), "TESTO - dario954 text editor --- version %s", TESTO_VERSION);

	// Se la finestra è più stretta del messaggio, lo tronchiamo
	if (welcomelen > E.screencols) {
		welcomelen = E.screencols;
	}

	// Spazio libero a sinistra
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
```

- **Troncamento:** se il terminale è più stretto del messaggio, scriviamo solo i primi `E.screencols` caratteri, altrimenti il messaggio andrebbe a capo rompendo il disegno.
- **Centratura:** lo spazio libero è `E.screencols - welcomelen`; metà va a sinistra. Ad esempio con 80 colonne e un messaggio di 46 caratteri, `padding` vale `(80 - 46) / 2 = 17`.
- **La tilde:** anche la riga del messaggio è una riga vuota dell'editor, quindi deve iniziare con `~`. La tilde occupa il primo spazio del padding, per questo lo decrementiamo di uno; gli spazi rimanenti vengono aggiunti con il `while`.

## 3.11 Move the Cursor
La gestione del movimento del cursore viene gestito aggiungendo a monte il salvataggio della posizione sulle coordinate orizzonatli e verticali del cursore nella variabile globale `E` con i valori interi `E.cx` ed `E.cy`. Viene poi realizzata una funzione dedicata chiamata `moveCursor()` aggiunta a sua volta alla funzione nata per processare qualsiasi tipologia di input passato al programma ovvero la `processReadKey()`. Segue la struttura creata:
``` c
/*
 * La funzione accetta un char e aggiorna la posizione del cursore nella struct globale 
 */
void moveCursor(char key) {
	switch (key) {
		case 'w':
			E.cy--;
			break;
		case 'a':
			E.cx--;
			break;
		case 's':
			E.cy++;
			break;
		case 'd':
			E.cx++;
			break;
	}
}
```

Struct globale aggiornata
``` c
struct editorConfig {

	int cx;
	int cy;

	int screencols;
	int screenrows;
	struct termios origin_raw;
};
```

Attenzione al verso: la riga `0` è quella **in alto**, quindi salire (`w`) significa **diminuire** `cy` e scendere (`s`) significa aumentarlo. Nella prima stesura i due casi erano invertiti.

### Drawing the cursor
Modificare `E.cx` ed `E.cy` non sposta nulla sullo schermo: sono solo numeri in memoria. Il cursore viene spostato davvero in `refreshScreen()`, che dopo aver disegnato le righe accoda la sequenza `\x1b[<riga>;<colonna>H`:

``` c
char buf[32];
snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cy + 1, E.cx + 1);
aBufferAppend(&ab, buf, strlen(buf));
```

- Usiamo `snprintf()` perché la sequenza contiene numeri che cambiano a ogni refresh, quindi va costruita al momento.
- Il `+ 1` serve perché per noi la prima riga e la prima colonna sono `0`, mentre per il terminale sono `1`.
- La lunghezza non è fissa (`\x1b[1;1H` sono 6 byte, `\x1b[24;80H` sono 8), quindi la calcoliamo con `strlen()`.

Dopo questa sequenza non deve esserci nessun altro `\x1b[H`, altrimenti il cursore tornerebbe subito in alto a sinistra e sembrerebbe non muoversi mai. Era proprio il bug della prima versione.

Ovviamente le lettere contrasegnate per il movimento del cursore non sono esttatamente le migliori opzioni, in quanto ci servono per formulare le parole che comporranno le frasi che comporrano il contenuto del file (che mio padre al mercato comprò). Dunque scelgo di utilizzare le freccette della mia tastiera. Come abbiamo detto poco sopra, tutti i tasti e in particolare le combinazioni di questi, vengono identificate e convertite in un formato definito *escape sequance*.

Le freccette sono identificate tutte da almeno 3 parti: la prima è sempre uguale ed è `\x1b` dopo di che abbiamo `[` e infine la parte che varia in base alla freccia che premiamo è una delle seguenti: `A`,`B`,`C`,`D`. Abbiamo già la struttura giusta, modifichiamo la `readKey()`:
``` c
char readKey() {
	int nread;
	char c = '\0';

	nread = read(STDIN_FILENO, &c, 1);
	if (nread == -1) {
		die("read");
	}

	// Start ...
	if (c == '\x1b') {
		char seq[3];

		if (read(STDIN_FILENO, &seq[0], 1) == -1) {
			return '\x1b';
		}

		if (read(STDIN_FILENO, &seq[1], 1) == -1) {
			return '\x1b';
		}

		if (seq[0] == '[') {
			switch (seq[1]) {
				case 'A': return 'w';
				case 'B': return 's';
				case 'C': return 'd';
				case 'D': return 'a';
			}
		}

		return '\x1b';

	} else {
		return c;
	}

	// ... End
} 
```
Quando arriva un `\x1b`, la funzione prova a leggere altri due byte, `seq[0]` e `seq[1]`. Se sono `[` seguito da una lettera tra `A` e `D`, si tratta di una freccia: `A` è su, `B` è giù, `C` è **destra** e `D` è **sinistra**. In tutti gli altri casi restituiamo semplicemente `\x1b`, come se fosse stato premuto il solo tasto *Escape*.

Trasformiamo in costanti le istanze di `w`,`a`,`s`,`d`:
``` c
enum editorKey {
	ARROW_LEFT = 'a',
	ARROW_RIGHT = 'd',
	ARROW_UP = 'w',
	ARROW_DOWN = 's'
};
```

### What is the special type `enum`?
Un `enum` (*enumerazione*) è un tipo che definisce un insieme di **costanti intere con un nome**:

``` c
enum nome {
	COSTANTE_A,
	COSTANTE_B = 10,
	COSTANTE_C
};
```

- Gli elementi sono separati da virgole e la definizione si chiude con `};`, come una struct.
- Se non specifichiamo un valore, il primo elemento vale `0` e ogni elemento successivo vale il precedente `+ 1`. Nell'esempio: `COSTANTE_A = 0`, `COSTANTE_B = 10`, `COSTANTE_C = 11`.
- I nomi possono essere usati ovunque serva un intero, anche nei `case` di uno `switch`.

Rispetto a scrivere i numeri direttamente, il codice diventa leggibile (`case ARROW_UP:` invece di `case 1002:`), e se un valore cambia basta modificarlo in un solo punto. Rispetto a una serie di `#define`, l'`enum` assegna i valori in automatico e raggruppa le costanti che appartengono allo stesso concetto.

### Why the arrows are worth 1000
Mappare le frecce su `w`, `a`, `s`, `d` ha un difetto evidente: premendo la lettera `w` il cursore salirebbe, invece di scriverla. Le frecce hanno bisogno di valori che **nessun tasto normale può produrre**. Un `char` arriva al massimo a 255, quindi partendo da `1000` siamo sicuri di non confonderci:

``` c
enum editorKey {
	ARROW_LEFT = 1000,
	ARROW_RIGHT,  // 1001
	ARROW_UP,     // 1002
	ARROW_DOWN    // 1003
};
```

Un valore come `1000` però non entra in un `char`, quindi `readKey()` deve restituire un `int`, e di conseguenza anche la variabile in `processReadKey()` e il parametro di `moveCursor()` diventano `int`:

``` c
int readKey() {
	int nread;
	char c = '\0';

	nread = read(STDIN_FILENO, &c, 1);
	if (nread == -1) {
		die("read");
	}

	if (c == '\x1b') {
		char seq[3];

		// read() restituisce 0 in caso di timeout: è stato premuto solo ESC
		if (read(STDIN_FILENO, &seq[0], 1) != 1) return '\x1b';
		if (read(STDIN_FILENO, &seq[1], 1) != 1) return '\x1b';

		if (seq[0] == '[') {
			switch (seq[1]) {
				case 'A': return ARROW_UP;
				case 'B': return ARROW_DOWN;
				case 'C': return ARROW_RIGHT;
				case 'D': return ARROW_LEFT;
			}
		}

		return '\x1b';
	} else {
		return c;
	}
}
```

Il controllo sulle due `read()` aggiuntive è `!= 1` e non `== -1`. Quando l'utente preme solo *Escape* non arriva nessun altro byte, e grazie a `VTIME` la `read()` restituisce `0` dopo 100 ms (vedi 3.2). Con il controllo `== -1` questo caso non verrebbe riconosciuto e il programma andrebbe avanti leggendo valori casuali da `seq`.

### Keeping the cursor inside the screen
Senza limiti, `E.cx` ed `E.cy` potrebbero diventare negativi o superare le dimensioni della finestra, generando sequenze come `\x1b[0;-3H` che il terminale non sa interpretare. In `moveCursor()` spostiamo il cursore solo se resta dentro lo schermo:

``` c
void moveCursor(int key) {
	switch (key) {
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
```

Il limite è `screenrows - 1` (e `screencols - 1`) perché le coordinate partono da `0`: in uno schermo di 24 righe, l'ultima è la riga `23`.

E in `processReadKey()` le frecce vengono inoltrate a `moveCursor()`:

``` c
switch (c) {
	case ARROW_UP:
	case ARROW_RIGHT:
	case ARROW_DOWN:
	case ARROW_LEFT:
		moveCursor(c);
		break;

	case CTRL_KEY('q'):
		// ...
}
```

Più `case` uno sotto l'altro senza `break` condividono lo stesso codice: qualsiasi freccia esegue `moveCursor(c)`.

## 3.12 Page Up and Page Down Keys


# 4 Program Flow
Mettendo insieme tutti i pezzi, il programma segue sempre lo stesso schema:

``` c
int main() {
	enableRawMode();   // 1. terminale in raw mode
	initEditor();      // 2. cursore a (0,0) e misura della finestra

	while (1) {
		refreshScreen();   // 3. disegna lo schermo
		processReadKey();  // 4. attende un tasto e reagisce
	}

	return 0;
}
```

1. **`enableRawMode()`** salva la configurazione originale del terminale, registra `disableRawMode()` con `atexit()` e attiva la raw mode.
2. **`initEditor()`** azzera la posizione del cursore e salva le dimensioni della finestra in `E`.
3. **`refreshScreen()`** costruisce nell'append buffer l'intero fotogramma (tilde, messaggio di benvenuto, posizione del cursore) e lo invia con una sola `write()`.
4. **`processReadKey()`** legge un tasto con `readKey()` e decide cosa fare: le frecce spostano il cursore, `Ctrl+Q` termina il programma. Se entro 100 ms non arriva nulla, non fa niente e il ciclo ricomincia.

Ad esempio, ecco cosa succede quando premiamo la freccia giù:

```
freccia giù premuta
  → il terminale invia i byte  \x1b  [  B
  → readKey() li riconosce e restituisce ARROW_DOWN
  → processReadKey() chiama moveCursor(ARROW_DOWN)
  → moveCursor() incrementa E.cy (se non siamo sull'ultima riga)
  → il ciclo ricomincia: refreshScreen() invia \x1b[2;1H
  → il cursore appare una riga più in basso
```

Quando premiamo `Ctrl+Q`, `processReadKey()` pulisce lo schermo e chiama `exit(0)`, che esegue `disableRawMode()` e restituisce il terminale nello stato in cui lo avevamo trovato.


# 5 Section: A Text Viewer
Questa sezione implementerà nel nostro codice tutta la parte inerente al salvataggio del testo e della sua medesima visualizzazione. La sezione precedente a questa si è occupata di implementare le basi del nostro programma. 

La prima cosa che ci serve fare è definire una struttra in grado di salvare (storing) i dati di una riga di testo:
``` c
typedef struct erow {
	int size; 
	char *chars;
} erow;
```
- `size` : Indica la dimensione della stringa di testo in byte, salrvirà nel momento in cui bisognerà passare 

Inoltre definiamo una di queste strutture nella nostra struct globale delle configurazioni del terminale:
``` c
struct editorConfig {
	int cx;
	int cy;

	int screencols;
	int screenrows;
	struct termios origin_raw;

	int numrows;
	erow row;
};
struct editorConfig E;
```
Realizziamo una funzione tale da poter "hard codare" una stringa al suo interno:
``` c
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
	E.rownum = 1; 
}
```






