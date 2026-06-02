#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <stdint.h>

#define N 5

/*
 * Monitor: jedan mutex štiti sve dijeljeno stanje.
 * red[i] — uvjetna varijabla za filozofa i; čeka na njoj
 *           dok mu obje vilice nisu slobodne.
 *
 * Vilice:  vilica[i] je lijeva vilica filozofa i
 *          i desna vilica filozofa (i-1+N)%N.
 *          Filozof i treba vilica[i] i vilica[(i+1)%N].
 */
int             vilica[N];                          /* 1=slobodna, 0=zauzeta */
char            filozof[N];                         /* 'O', 'o', 'X'         */
pthread_mutex_t monitor = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  red[N];

/* ------------------------------------------------------------------ */
/*  Ispis stanja — mora se zvati unutar zaključanog monitora           */
/* ------------------------------------------------------------------ */
static const char *opis[] = {
    [0] = "čeka VILICE",
    [1] = "počeo  JESTI",
    [2] = "završio JESTI",
};
/*
 * Funkcija ispisuje trenutno stanje svih filozofa i vilica.
 * Koristi se za praćenje rada simulacije i prikaz promjena
 * tijekom razmišljanja, čekanja i jedenja.
 *
 * Funkcija se poziva unutar monitora kako bi prikaz stanja
 * uvijek bio konzistentan.
 */

static void ispisi_stanje(int n, int tip) {
    printf("Filozof %d %-14s  [ ", n, opis[tip]);
    for (int i = 0; i < N; i++) {
        /* Istakni promijenjenog filozofa zvjezdicom */
        if (i == n)
            printf("*%c  ", filozof[i]);
        else
            printf(" %c  ", filozof[i]);
    }
    printf("]");

    /* Opcijski prikaz stanja vilica */
    printf("  vilice:[");
    for (int i = 0; i < N; i++)
        printf("%d", vilica[i]);
    printf("]\n");
    fflush(stdout);
}

/* ------------------------------------------------------------------ */
/*  JESTI — srž monitora                                               */
/* ------------------------------------------------------------------ */
/*
 * Funkcija implementira ulazak filozofa u kritični odsječak
 * i pokušaj uzimanja obje potrebne vilice.
 *
 * Ako neka od vilica nije slobodna, filozof čeka na svojoj
 * uvjetnoj varijabli. Kada dobije obje vilice, jede određeno
 * vrijeme, vraća vilice i budi susjede koji možda čekaju.
 */
static void jesti(int n) {
    /* === ulaz u kritični odsječak === */
    pthread_mutex_lock(&monitor);

    /* Zahtijeva vilice; čeka ako ijedna nije slobodna */
    filozof[n] = 'o';
    ispisi_stanje(n, 0);

    while (vilica[n] == 0 || vilica[(n + 1) % N] == 0)
        pthread_cond_wait(&red[n], &monitor);   /* atomarno otpušta mutex i čeka */

    /* Atomarno uzima obje vilice unutar monitora → nema deadlocka */
    vilica[n] = vilica[(n + 1) % N] = 0;
    filozof[n] = 'X';
    ispisi_stanje(n, 1);

    pthread_mutex_unlock(&monitor);
    /* === izlaz iz kritičnog odsječka === */

    sleep(2);   /* njam njam — izvan monitora, drugi mogu raditi */

    /* === ulaz u kritični odsječak === */
    pthread_mutex_lock(&monitor);

    /* Vraća vilice i budi susjede koji čekaju */
    filozof[n] = 'O';
    vilica[n] = vilica[(n + 1) % N] = 1;
    pthread_cond_signal(&red[(n - 1 + N) % N]);   /* lijevi susjed */
    pthread_cond_signal(&red[(n + 1) % N]);        /* desni susjed  */
    ispisi_stanje(n, 2);

    pthread_mutex_unlock(&monitor);
    /* === izlaz iz kritičnog odsječka === */
}

/* ------------------------------------------------------------------ */
/*  MISLITI — izvan monitora                                           */
/* ------------------------------------------------------------------ */
/*
 * Funkcija simulira razmišljanje filozofa.
 * Tijekom razmišljanja filozof ne koristi zajedničke resurse
 * pa se funkcija izvršava izvan monitora.
 */
static void misliti(int n) {
    (void)n;
    sleep(3);
}

/* ------------------------------------------------------------------ */
/*  Dretva filozofa                                                     */
/* ------------------------------------------------------------------ */
/*
 * Funkcija predstavlja životni ciklus jednog filozofa.
 * Filozof neprekidno izmjenjuje razmišljanje i jedenje,
 * što odgovara klasičnom problemu filozofa za stolom.
 *
 * Svaki filozof radi u zasebnoj dretvi.
 */
void *philosopher(void *arg) {
    int n = (int)(intptr_t)arg;
    while (1) {
        misliti(n);
        jesti(n);
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/*  main                                                                */
/* ------------------------------------------------------------------ */
/*
 * Glavna funkcija programa.
 * Inicijalizira vilice, filozofe, mutex i uvjetne varijable,
 * zatim stvara dretve koje predstavljaju filozofe.
 *
 * Nakon pokretanja simulacija radi beskonačno dugo, a svaki
 * filozof neovisno razmišlja i pokušava jesti kada dobije vilice.
 */
int main(void) {
    pthread_t threads[N];

    /* Inicijalizacija dijeljenog stanja */
    for (int i = 0; i < N; i++) {
        vilica[i]  = 1;
        filozof[i] = 'O';
        pthread_cond_init(&red[i], NULL);
    }

    printf("=== Problem filozofa za stolom (N=%d) ===\n", N);
    printf("Stanja: *X=jede  *o=čeka vilice  *O=misli  |  vilice: 1=slobodna 0=zauzeta\n");
    printf("Početak: [ ");
    for (int i = 0; i < N; i++) printf(" %c  ", filozof[i]);
    printf("]\n\n");

    /* Pokretanje dretvi */
    for (int i = 0; i < N; i++)
        pthread_create(&threads[i], NULL, philosopher, (void *)(intptr_t)i);

    /* Beskonačan rad — Ctrl+C za izlaz */
    for (int i = 0; i < N; i++)
        pthread_join(threads[i], NULL);

    /* Čišćenje (nikad dosegnuto u normalnom radu) */
    for (int i = 0; i < N; i++)
        pthread_cond_destroy(&red[i]);

    return EXIT_SUCCESS;
}

/*Program implementira klasični Problem filozofa za stolom koristeći POSIX dretve (pthreads) i 
monitor kao mehanizam sinkronizacije. Pet filozofa sjedi za okruglim stolom, između svakoga je jedna vilica, 
a svaki filozof naizmjenično razmišlja i jede — ali za jelo su mu potrebne obje vilice (lijeva i desna).

Inicijalizacija
Na početku se inicijaliziraju sve vilice kao slobodne (vilica[i] = 1), svi filozofi kao aktivni 
(filozof[i] = 'O'), te po jedna uvjetna varijabla (red[i]) za svakog filozofa. 
Zatim se kreira pet dretvi koje rade beskonačno — svaka predstavlja jednog filozofa koji neprekidno izmjenjuje razmišljanje i jedenje.

Razmišljanje
Razmišljanje je jednostavno — filozof čeka 3 sekunde (sleep(3)) i ne koristi nikakve dijeljene resurse.
 Ova faza se izvršava izvan monitora, što znači da drugi filozofi mogu slobodno jesti za to vrijeme.

Jedenje i monitor
Jedenje je zaštićeno monitorom — jednim mutexom koji štiti cijelo dijeljeno stanje. 
Kada filozof želi jesti, zaključava mutex i provjerava jesu li obje njegove vilice slobodne. 
Ako nije slobodna barem jedna, čeka na svojoj uvjetnoj varijabli (pthread_cond_wait) što 
atomarno otpušta mutex i blokira filozofa — time drugi filozofi mogu raditi. Kada susjed završi s jelom i 
vrati vilice, budi čekajuće susjede pozivom pthread_cond_signal. Probujeni filozof ponovo provjerava uvjet u
 while petlji jer se mogu pojaviti lažna buđenja ili susjed može biti brži.
Kada dobije obje vilice, filozof ih atomarno uzima unutar monitora, otključava mutex i jede izvan monitora 
(sleep(2)) — time se ne blokira ostale filozofe za vrijeme jela. Nakon jela ponovo zaključava monitor, vraća obje vilice, 
budi lijevog i desnog susjeda i izlazi.

Zašto nema deadlocka
Klasični problem filozofa pati od deadlocka — svi istovremeno uzmu lijevu vilicu i čekaju desnu zauvijek. 
Ovdje je to riješeno tako da filozof nikad ne uzima vilice jednu po jednu — obje se uzimaju atomarno unutar 
monitora tek kada su obje slobodne. Ako nisu, filozof čeka ne držeći ništa, čime se deadlock u potpunosti eliminiše*/