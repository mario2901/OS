#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/sem.h>
#include <sys/ipc.h>
#include <sys/types.h>

/*
 * Indeksi semafora u skupu (4 semafora):
 *
 *  SEM_KAPIJA     – kapija za ukrcaj; init = N
 *                   P(KAPIJA)  → posjetitelj čeka slobodno mjesto
 *                   V(KAPIJA)  → vrtuljak otvara za sljedeću grupu
 *
 *  SEM_SVI_SJEDE  – broji koliko je posjetitelja sjelo; init = 0
 *                   V(SVI_SJEDE) → posjetitelj javi da je sjeo
 *                   P×N(SVI_SJEDE) → vrtuljak čeka da su SVI sjeli
 *
 *  SEM_VOZNJA     – signal kraja vožnje posjetiteljima; init = 0
 *                   V×N(VOZNJA) → vrtuljak pusti sve da izađu
 *                   P(VOZNJA)   → posjetitelj čeka kraj vožnje
 *
 *  SEM_SVI_IZASLI – broji koliko je posjetitelja izašlo; init = 0
 *                   V(SVI_IZASLI) → posjetitelj javi izlaz
 *                   P×N(SVI_IZASLI) → vrtuljak čeka da su SVI izašli
 */
#define SEM_KAPIJA      0
#define SEM_SVI_SJEDE   1
#define SEM_VOZNJA      2
#define SEM_SVI_IZASLI  3
#define NUM_SEMS        4

/* union semun nije uvijek eksportiran iz sys/sem.h */
union semun {
    int              val;
    struct semid_ds *buf;
    unsigned short  *array;
};
/*
 * Globalni identifikator skupa semafora.
 * Sve dretve koriste isti skup semafora za sinkronizaciju rada
 * između posjetitelja i vrtuljka.
 */
static int semid;

/*
 * N predstavlja broj sjedišta na vrtuljku.
 * num_visitors je ukupan broj posjetitelja, a num_cycles broj
 * vožnji koje vrtuljak mora obaviti.
 */
static int N;            /* broj sjedišta */
static int num_visitors; /* ukupno posjetitelja (višekratnik od N) */
static int num_cycles;   /* num_visitors / N */

/* --- semop omotači --- */
/*
 * Funkcija izvodi P (wait) operaciju nad semaforom.
 * Smanjuje vrijednost semafora za n i po potrebi blokira dretvu
 * dok resurs ne postane dostupan.
 */
static void P_n(int s, int n) {
    struct sembuf op = { (unsigned short)s, (short)(-n), 0 };
    if (semop(semid, &op, 1) == -1) { perror("semop P"); exit(EXIT_FAILURE); }
}
/*
 * Funkcija izvodi V (signal) operaciju nad semaforom.
 * Povećava vrijednost semafora za n i omogućuje nastavak rada
 * dretvama koje čekaju na taj semafor.
 */
static void V_n(int s, int n) {
    struct sembuf op = { (unsigned short)s, (short)(+n), 0 };
    if (semop(semid, &op, 1) == -1) { perror("semop V"); exit(EXIT_FAILURE); }
}
#define P(s)  P_n((s), 1)
#define V(s)  V_n((s), 1)

/* ------------------------------------------------------------------ */
/*  POSJETITELJ                                                         */
/* ------------------------------------------------------------------ */
/*
 * Funkcija predstavlja ponašanje jednog posjetitelja vrtuljka.
 * Posjetitelj čeka slobodno mjesto, sjeda na vrtuljak, čeka kraj
 * vožnje te nakon izlaska obavještava vrtuljak da je napustio sjedište.
 *
 * Sinkronizacija između posjetitelja i vrtuljka ostvarena je pomoću
 * semafora koji kontroliraju ulazak, vožnju i izlazak.
 */
void *visitor(void *arg) {
    int id = *(int *)arg;
    unsigned int seed = (unsigned int)id;

    /* Slučajno kašnjenje dolaska — svaki posjetitelj ima vlastiti seed */
    sleep(rand_r(&seed) % 3 + 1);
    printf("Posjetitelj %2d: stigao, čeka slobodno sjedište\n", id);

    /* [1] Čekaj slobodno sjedište i dozvolu ulaska (kapija) */
    P(SEM_KAPIJA);

    /* [2] Sjeo — javi vrtuljku */
    printf("Posjetitelj %2d: SJEO  (slobodnih mjesta preostalo: %d)\n",
           id, semctl(semid, SEM_KAPIJA, GETVAL));
    V(SEM_SVI_SJEDE);

    /* [3] Čekaj kraj vožnje */
    P(SEM_VOZNJA);

    /* [4] Ustao — javi vrtuljku */
    printf("Posjetitelj %2d: USTAO, napušta vrtuljak\n", id);
    V(SEM_SVI_IZASLI);

    printf("Posjetitelj %2d: završio\n", id);
    return NULL;
}

/* ------------------------------------------------------------------ */
/*  VRTULJAK                                                            */
/* ------------------------------------------------------------------ */
/*
 * Funkcija predstavlja rad vrtuljka.
 * Vrtuljak čeka da se popune sva sjedišta, pokreće vožnju,
 * čeka da svi posjetitelji izađu te zatim otvara kapiju za novu grupu.
 *
 * Ovaj postupak ponavlja se onoliko puta koliko je potrebno
 * da svi posjetitelji obave svoju vožnju.
 */
void *carousel(void *arg) {
    (void)arg;

    for (int c = 1; c <= num_cycles; c++) {
        printf("\n[Vrtuljak] --- ciklus %d/%d: čeka %d posjetitelja ---\n",
               c, num_cycles, N);

        /* [A] Atomarno čekaj dok sva N sjedišta nisu popunjena */
        P_n(SEM_SVI_SJEDE, N);

        printf("[Vrtuljak] Sva sjedišta popunjena — KREĆE!\n");
        sleep(2);  /* trajanje vožnje */
        printf("[Vrtuljak] Vožnja gotova — STAJE.\n");

        /* [B] Pusti svih N posjetitelja da izađu */
        V_n(SEM_VOZNJA, N);

        /* [C] Atomarno čekaj dok svi nisu izašli */
        P_n(SEM_SVI_IZASLI, N);
        printf("[Vrtuljak] Svi posjetitelji izašli.\n");

        /* [D] Otvori kapiju za sljedeću grupu (ne u zadnjem ciklusu) */
        if (c < num_cycles) {
            V_n(SEM_KAPIJA, N);
            printf("[Vrtuljak] Kapija otvorena za sljedeću grupu.\n");
        }
    }

    printf("\n[Vrtuljak] Svi ciklusi završeni. Vrtuljak se gasi.\n");
    return NULL;
}

/* ------------------------------------------------------------------ */
/*  MAIN                                                                */
/* ------------------------------------------------------------------ */
/*
 * Glavna funkcija programa.
 * Učitava broj sjedišta i posjetitelja, inicijalizira semafore,
 * stvara dretvu vrtuljka i dretve posjetitelja te čeka njihov završetak.
 *
 * Nakon završetka rada oslobađa zauzetu memoriju i uništava
 * skup semafora kako ne bi ostali zauzeti resursi u sustavu.
 */
int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Upotreba: %s <N_sjedista> <broj_posjetitelja>\n", argv[0]);
        return EXIT_FAILURE;
    }

    N            = atoi(argv[1]);
    num_visitors = atoi(argv[2]);

    if (N < 1 || num_visitors < N) {
        fprintf(stderr, "Greška: treba N >= 1 i broj_posjetitelja >= N\n");
        return EXIT_FAILURE;
    }

    /* Zaokruži na višekratnik od N kako bi svaki ciklus bio potpun */
    if (num_visitors % N != 0) {
        int orig = num_visitors;
        num_visitors = (num_visitors / N) * N;
        fprintf(stderr,
                "Upozorenje: %d posjetitelja zaokruženo na %d (višekratnik od %d)\n",
                orig, num_visitors, N);
    }
    num_cycles = num_visitors / N;

    printf("=== Vrtuljak: %d sjedišta | %d posjetitelja | %d ciklusa ===\n\n",
           N, num_visitors, num_cycles);

    /* Kreiraj i inicijaliziraj skup semafora */
    semid = semget(IPC_PRIVATE, NUM_SEMS, IPC_CREAT | 0600);
    if (semid == -1) { perror("semget"); return EXIT_FAILURE; }

    union semun su;
    su.val = N; semctl(semid, SEM_KAPIJA,     SETVAL, su);
    su.val = 0; semctl(semid, SEM_SVI_SJEDE,  SETVAL, su);
    su.val = 0; semctl(semid, SEM_VOZNJA,     SETVAL, su);
    su.val = 0; semctl(semid, SEM_SVI_IZASLI, SETVAL, su);

    /* Alociraj dretve i ID-ove */
    pthread_t *vthreads = malloc((size_t)num_visitors * sizeof(pthread_t));
    int       *ids      = malloc((size_t)num_visitors * sizeof(int));
    if (!vthreads || !ids) {
        fprintf(stderr, "malloc greška\n");
        free(vthreads); free(ids);
        semctl(semid, 0, IPC_RMID);
        return EXIT_FAILURE;
    }

    /* Pokreni dretvu vrtuljka i sve posjetitelje */
    pthread_t cthread;
    pthread_create(&cthread, NULL, carousel, NULL);

    for (int i = 0; i < num_visitors; i++) {
        ids[i] = i + 1;
        pthread_create(&vthreads[i], NULL, visitor, &ids[i]);
    }

    /* Čekaj završetak svih dretvi */
    for (int i = 0; i < num_visitors; i++)
        pthread_join(vthreads[i], NULL);
    pthread_join(cthread, NULL);

    free(vthreads);
    free(ids);

    /* Uništi skup semafora */
    semctl(semid, 0, IPC_RMID);
    printf("\nSemafori uništeni. Program završen.\n");

    return EXIT_SUCCESS;
}
/*Ako te profesor pita "koja je uloga svakog semafora?"

Odgovor:

SEM_KAPIJA → kontrolira ulazak na vrtuljak, broj slobodnih sjedišta.
SEM_SVI_SJEDE → vrtuljak preko njega saznaje da su sva mjesta popunjena.
SEM_VOZNJA → signalizira posjetiteljima da je vožnja završila i da mogu izaći.
SEM_SVI_IZASLI → vrtuljak preko njega saznaje da su svi posjetitelji napustili vrtuljak.

Program simulira sustav upravljanja vrtuljkom koristeći POSIX dretve (pthreads) i System V semafore za sinkronizaciju. 
Svaka dretva predstavlja jednog posjetitelja, a posebna dretva predstavlja sam vrtuljak koji koordinira cijeli proces ukrcaja,
 vožnje i iskrcaja.Pokretanje i inicijalizacija. Program se pokreće s dva argumenta — brojem sjedišta na vrtuljku i ukupnim 
 brojem posjetitelja. Broj posjetitelja mora biti višekratnik broja sjedišta kako bi svaki ciklus bio potpun — ako nije, 
 program ga automatski zaokružuje. Nakon toga kreira se skup od četiri semafora koji kontroliraju cijeli tok sinkronizacije.
 Uloga semafora Svaki semafor ima precizno definiranu ulogu:

SEM_KAPIJA —  kontrolira ulazak posjetitelja. Svaki posjetitelj koji ulazi 
smanjuje ga za 1, čime se sprječava prekoračenje kapaciteta.

SEM_SVI_SJEDE —  broji koliko je posjetitelja sjelo. Vrtuljak atomarno čeka dok 
vrijednost ne dosegne N, što znači da su sva sjedišta popunjena.

SEM_VOZNJA —  signalizira kraj vožnje. Vrtuljak ga poveća za N odjednom, 
čime istovremeno otpušta sve posjetitelje.

SEM_SVI_IZASLI —  broji izlaze. Vrtuljak čeka dok svi posjetitelji ne 
jave da su napustili vrtuljak.

Ponašanje posjetitelja Svaki posjetitelj nakon nasumičnog kašnjenja dolaska čeka slobodno 
sjedište blokirajući se na SEM_KAPIJA. Kada uđe, javlja vrtuljku da je sjeo povećanjem SEM_SVI_SJEDE, 
zatim čeka signal kraja vožnje na SEM_VOZNJA. Nakon vožnje ustaje i povećava SEM_SVI_IZASLI čime obavještava 
vrtuljak da je napustio sjedište.Ponašanje vrtuljka Vrtuljak u svakom ciklusu atomarno čeka da se sva N sjedišta 
popune smanjenjem SEM_SVI_SJEDE za N odjednom. Nakon što su svi sjeli, pokreće vožnju (simulirano s sleep(2)), 
zatim povećava SEM_VOZNJA za N kako bi istovremeno otpustio sve posjetitelje. Potom čeka da svi izađu atomarnim smanjenjem
 SEM_SVI_IZASLI za N, i tek tada otvara kapiju za sljedeću grupu povećanjem SEM_KAPIJA za N — osim u zadnjem ciklusu.
 Završetak programaNakon što svi ciklusi završe, glavni program čeka završetak svih dretvi pomoću pthread_join(), 
 slobađa alociranu memoriju i uništava skup semafora pozivom semctl(IPC_RMID) kako u sustavu ne bi ostali zauzeti resursi.
*/