#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

/* Struktura zajedničkih varijabli smještenih u shared memoriji */
/*
 * Struktura zajedničkih podataka smještena u shared memory segmentu.
 * Sadrži varijablu PRAVO koja određuje koji proces ima prednost
 * te polje ZASTAVICA koje označava želi li proces ući u kritični odsječak.
 */
typedef struct {
    int PRAVO;        /* koji proces ima prednost: 0 ili 1 */
    int ZASTAVICA[2]; /* ZASTAVICA[i]=1 znači da proces i želi ući u KO */
} SharedData;

/* Globalni ID segmenta i pokazivač - potrebni u signal handleru */
static int       shmid;
static SharedData *shared;

/* Ulazak u kritični odsječak - Dekkerov algoritam */
/*
 * Funkcija implementira ulazak u kritični odsječak pomoću Dekkerovog algoritma.
 * Proces postavlja svoju zastavicu kako bi označio da želi ući u kritični odsječak.
 * Ako i drugi proces želi ući, koristi se varijabla PRAVO kako bi se odredilo tko ima prednost.
 */
void udi_u_kriticni_odsjecak(int i, SharedData *s) {
    int j = 1 - i;

    s->ZASTAVICA[i] = 1;

    /* Čekaj dok drugi proces želi ući */
    while (s->ZASTAVICA[j] != 0) {
        /* Ako drugi ima prednost, povuci se i čekaj na nju */
        if (s->PRAVO == j) {
            s->ZASTAVICA[i] = 0;
            while (s->PRAVO == j)
                ; /* busy wait dok prednost nije naša */
            s->ZASTAVICA[i] = 1;
        }
    }
}

/* Izlazak iz kritičnog odsječka - preda prednost drugom procesu */
/*
 * Funkcija implementira izlazak iz kritičnog odsječka.
 * Nakon završetka rada u kritičnom odsječku predaje pravo drugom procesu
 * i spušta svoju zastavicu kako bi omogućila drugom procesu ulazak.
 */
void izadi_iz_kriticnog_odsjecka(int i, SharedData *s) {
    int j = 1 - i;
    s->PRAVO      = j;
    s->ZASTAVICA[i] = 0;
}

/* Tijelo procesa: 5 iteracija, svaka upiše 5 redaka unutar KO */
/*
 * Funkcija predstavlja posao koji izvršava svaki proces.
 * Proces pet puta pokušava ući u kritični odsječak, a unutar njega ispisuje
 * pet redaka uz odgodu od jedne sekunde kako bi se lakše uočila sinkronizacija.
 */
void proc(int i, SharedData *s) {
    int k, m;
    for (k = 1; k <= 5; k++) {
        udi_u_kriticni_odsjecak(i, s);

        /* --- kritični odsječak --- */
        for (m = 1; m <= 5; m++) {
            printf("Proces %d, k=%d, m=%d\n", i, k, m);
            fflush(stdout);
            sleep(1);
        }

        izadi_iz_kriticnog_odsjecka(i, s);
    }
}

/* SIGINT handler: odspoji i uništi shared memory, zatim ubij cijelu grupu */
/*
 * Ova funkcija obrađuje signal SIGINT koji se šalje pritiskom na Ctrl+C.
 * Prije završetka programa odspaja i briše segment zajedničke memorije
 * kako u sustavu ne bi ostali neiskorišteni resursi.
 */
void sigint_handler(int sig) {
    (void)sig;
    shmdt(shared);
    shmctl(shmid, IPC_RMID, NULL);
    kill(0, SIGKILL);
}
/*
 * Glavna funkcija programa.
 * Kreira i inicijalizira segment zajedničke memorije, postavlja obradu signala
 * te pomoću fork() stvara roditeljski i dječji proces. Oba procesa koriste
 * Dekkerov algoritam kako bi se međusobno sinkronizirala pri ulasku u kritični odsječak.
 */
int main(void) {
    pid_t pid;
    struct sigaction sa;

    /* 1. Zauzmi shared memory segment */
    shmid = shmget(IPC_PRIVATE, sizeof(SharedData), IPC_CREAT | 0600);
    if (shmid == -1) {
        perror("shmget");
        exit(1);
    }

    /* 2. Veži segment u adresni prostor procesa */
    shared = (SharedData *)shmat(shmid, NULL, 0);
    if (shared == (SharedData *)-1) {
        perror("shmat");
        shmctl(shmid, IPC_RMID, NULL);
        exit(1);
    }

    /* 3. Inicijaliziraj zajedničke varijable */
    shared->PRAVO       = 0;
    shared->ZASTAVICA[0] = 0;
    shared->ZASTAVICA[1] = 0;

    /* 4. Postavi SIGINT handler pomoću sigaction (roditelj i dijete nasljeđuju) */
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        shmdt(shared);
        shmctl(shmid, IPC_RMID, NULL);
        exit(1);
    }

    /* 5. Kreiraj dijete */
    pid = fork();
    if (pid == -1) {
        perror("fork");
        shmdt(shared);
        shmctl(shmid, IPC_RMID, NULL);
        exit(1);
    }

    if (pid == 0) {
        /* 6. Dijete: izvodi proc(1), zatim odspoji segment i izađi */
        proc(1, shared);
        shmdt(shared);
        exit(0);
    } else {
        /* 7. Roditelj: izvodi proc(0), pričeka dijete, počisti segment */
        proc(0, shared);
        wait(NULL);
        shmdt(shared);
        shmctl(shmid, IPC_RMID, NULL);
        exit(0);
    }
}

/*
Program demonstrira sinkronizaciju između dva procesa pomoću Dekkerovog algoritma, 
koristeći dijeljenu memoriju (shared memory) kao komunikacijski kanal.

Što program radi
Pri pokretanju, program kreira segment dijeljene memorije u koji smješta strukturu SharedData — 
ona sadrži varijablu PRAVO (koji proces ima prednost) i polje ZASTAVICA[2] (koji proces želi ući u kritični odsječak). 
Nakon inicijalizacije, pozivom fork() nastaju dva procesa — roditelj (proces 0) i dijete (proces 1) — koji dijele isti memorijski segment.
Svaki proces izvodi 5 iteracija, a u svakoj iteraciji pokušava ući u kritični odsječak unutar kojeg ispisuje 5 
redaka uz pauzu od jedne sekunde. Budući da oba procesa istovremeno rade, bez sinkronizacije bi njihovi
 ispisi bili isprepleteni i nedeterministički. Dekkerov algoritam to sprječava — garantira da u kritičnom odsječku u 
 svakom trenutku može biti samo jedan proces.

Dekkerov algoritam
Kada proces želi ući u kritični odsječak, podigne svoju zastavicu (ZASTAVICA[i] = 1) čime signalizira namjeru.
 Zatim provjerava je li drugi proces također podigao zastavicu. Ako jest, gleda varijablu PRAVO — ona određuje tko ima prednost.
  Proces koji nema prednost privremeno spušta svoju zastavicu i čeka u petlji dok mu prednost ne bude dodijeljena. 
  Nakon što završi s radom u kritičnom odsječku, proces predaje prednost drugom procesu i spušta svoju zastavicu, 
  čime drugom procesu omogućuje ulaz.

Dijeljenja memorija
Dijeljena memorija koristi se jer procesi nastali fork()-om imaju odvojene adresne prostore — promjena varijable u 
jednom procesu nije vidljiva drugome. shmget kreira segment, shmat ga vezuje u adresni prostor procesa, a shmdt / 
shmctl(IPC_RMID) ga odspajaju i brišu po završetku.

Upravljanje signalima
Registriran je handler za SIGINT (Ctrl+C) koji prije gašenja programa odspaja i briše segment dijeljene memorije te 
šalje SIGKILL cijeloj procesnoj grupi. Budući da dijete nasljeđuje handlere od roditelja, oba procesa reagiraju na 
ignal — čime se osigurava uredno čišćenje resursa bez obzira koji proces primi signal.
*/