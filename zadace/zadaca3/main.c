#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define MAX_TABLES  100
#define MAX_THREADS 100

/* Zajednička tablica stolova: 0 = slobodan, N = rezerviran od dretve N */
/*
 * Polje tables predstavlja stanje svih stolova u restoranu.
 * Vrijednost 0 označava slobodan stol, dok broj veći od 0 označava
 * identifikator dretve koja je uspješno rezervirala taj stol.
 */
int tables[MAX_TABLES];
int num_tables;
int num_threads;

pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

/* Provjera postoje li slobodni stolovi (indikativno, bez lokota) */
/*
 * Funkcija provjerava postoji li barem jedan slobodan stol.
 * Vraća 1 ako je pronađen slobodan stol, odnosno 0 ako su svi stolovi zauzeti.
 * Koristi se kao uvjet za nastavak rada dretvi.
 */
int ima_slobodnih(void) {
    for (int i = 0; i < num_tables; i++)
        if (tables[i] == 0) return 1;
    return 0;
}

/* Ispis stanja svih stolova i detalja pokušaja rezervacije */
/*
 * Funkcija ispisuje rezultat pokušaja rezervacije stola.
 * Prikazuje koja je dretva pokušala rezervirati koji stol te
 * trenutno stanje svih stolova nakon tog pokušaja.
 */
void ispisi_stanje(int id, int stol, int uspjelo) {
    printf("Dretva %2d -> stol %2d: %s\n",
           id, stol + 1, uspjelo ? "REZERVIRANO  ✓" : "već zauzeto  ✗");
    printf("  Stolovi:");
    for (int i = 0; i < num_tables; i++) {
        if (tables[i] == 0)
            printf("  [%2d: ---]", i + 1);
        else
            printf("  [%2d: D%02d]", i + 1, tables[i]);
    }
    printf("\n\n");
}
/*
 * Funkcija predstavlja tijelo svake dretve odnosno jednog korisnika.
 * Dretva nasumično bira stol i pokušava ga rezervirati sve dok postoji
 * barem jedan slobodan stol u sustavu.
 *
 * Kritični odsječak zaštićen je mutexom kako dvije dretve ne bi
 * istovremeno rezervirale isti stol.
 */
void *customer(void *arg) {
    int          id   = *(int *)arg;
    unsigned int seed = (unsigned int)id; /* svaka dretva ima vlastiti seed */

    /* Petlja traje dok god ima slobodnih stolova */
    while (ima_slobodnih()) {
        sleep(1); /* čekanje prije pokušaja rezervacije */

        /* Slučajan odabir stola (izvan kritičnog odsječka) */
        int stol = (int)(rand_r(&seed) % (unsigned)num_tables);

        /* --- ulaz u kritični odsječak --- */
        pthread_mutex_lock(&mutex);

        int uspjelo = 0;
        if (tables[stol] == 0) {     /* re-provjera unutar KO */
            tables[stol] = id;
            uspjelo = 1;
        }

        ispisi_stanje(id, stol, uspjelo);

        pthread_mutex_unlock(&mutex);
        /* --- izlaz iz kritičnog odsječka --- */
    }

    return NULL;
}
/*
 * Glavna funkcija programa.
 * Učitava broj dretvi i stolova, inicijalizira zajedničke podatke,
 * kreira dretve te čeka njihov završetak pomoću pthread_join().
 *
 * Nakon završetka svih dretvi ispisuje konačno stanje rezervacija
 * i oslobađa resurse povezane s mutexom.
 */
int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Upotreba: %s <broj_dretvi> <broj_stolova>\n", argv[0]);
        return EXIT_FAILURE;
    }

    num_threads = atoi(argv[1]);
    num_tables  = atoi(argv[2]);

    if (num_threads < 1 || num_threads > MAX_THREADS ||
        num_tables  < 1 || num_tables  > MAX_TABLES) {
        fprintf(stderr, "Greška: argumenti moraju biti između 1 i %d.\n", MAX_TABLES);
        return EXIT_FAILURE;
    }

    /* Inicijalizacija — svi stolovi slobodni */
    for (int i = 0; i < num_tables; i++)
        tables[i] = 0;

    pthread_t threads[MAX_THREADS];
    int       ids[MAX_THREADS];

    /* Kreiranje dretvi */
    for (int i = 0; i < num_threads; i++) {
        ids[i] = i + 1;
        if (pthread_create(&threads[i], NULL, customer, &ids[i]) != 0) {
            perror("pthread_create");
            return EXIT_FAILURE;
        }
    }

    /* Čekanje na završetak svih dretvi */
    for (int i = 0; i < num_threads; i++)
        pthread_join(threads[i], NULL);

    pthread_mutex_destroy(&mutex);

    printf("Sve dretve završile. Konačno stanje stolova:\n  ");
    for (int i = 0; i < num_tables; i++) {
        if (tables[i] == 0)
            printf("[%2d: ---] ", i + 1);
        else
            printf("[%2d: D%02d] ", i + 1, tables[i]);
    }
    printf("\n");

    return EXIT_SUCCESS;
}
/*
Program simulira sustav rezervacije stolova u restoranu koristeći POSIX dretve (pthreads) i mutex za sinkronizaciju. 
Svaka dretva predstavlja jednog korisnika koji pokušava rezervirati stol, a mutex osigurava da dvije dretve 
ne mogu istovremeno rezervirati isti stol.

Pokretanje i inicijalizacija
Program se pokreće s dva argumenta — brojem korisnika (dretvi) i brojem stolova. Nakon provjere ispravnosti argumenata, 
inicijalizira polje tables[] gdje vrijednost 0 označava slobodan stol, a broj veći od nule identifikator 
dretve koja ga je rezervirala. Zatim se pozivom pthread_create() kreiraju sve dretve koje počinju istovremeno raditi.

Ponašanje svake dretve
Svaka dretva u petlji provjerava postoji li još slobodnih stolova pozivom ima_slobodnih(). 
Dok god ih ima, čeka jednu sekundu, nasumično odabire stol pomoću rand_r() — koji je thread-safe za razliku od rand() —
 i pokušava ga rezervirati. Nasumičnost je postignuta tako da svaka dretva ima vlastiti seed inicijaliziran na njen identifikator, 
 čime se izbjegavaju jednaki odabiri.

Kritični odsječak i mutex
Provjera slobodnosti i upis rezervacije moraju biti atomarna operacija —
 bez zaštite, dvije dretve bi mogle istovremeno provjeriti isti stol, utvrditi da je slobodan i obje ga rezervirati.
  Mutex to sprječava: pthread_mutex_lock() blokira sve ostale dretve dok jedna radi unutar kritičnog odsječka, 
  a pthread_mutex_unlock() ih otpušta. Važno je primijetiti da se stol ponovo provjerava unutar kritičnog odsječka jer je moglo 
  proći vremena između vanjske provjere i zaključavanja mutexe.

Završetak programa
Svaka dretva završava sama od sebe čim utvrdi da nema više slobodnih stolova. 
Glavni program čeka završetak svih dretvi pomoću pthread_join(), zatim ispisuje konačno stanje svih stolova i oslobađa 
mutex s pthread_mutex_destroy().*/