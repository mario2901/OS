#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <math.h>

#define OBRADA_FILE "obrada.txt"
#define STATUS_FILE "status.txt"

/* Globalna varijabla - trenutni broj u obradi */
volatile int trenutni_broj = 0;


/* Upis broja u status.txt (prepisuje sadrzaj) 
Otvara datoteku status.txt i u nju zapisuje proslijeđeni broj.
 Koristi se za spremanje trenutnog stanja obrade kako bi program nakon 
 ponovnog pokretanja mogao nastaviti gdje je stao.
*/
void zapisi_status(int broj) {
    FILE *f = fopen(STATUS_FILE, "w");
    if (f) {
        fprintf(f, "%d\n", broj);
        fclose(f);
    }
}

/* Citanje broja iz status.txt 
Otvara datoteku status.txt i čita broj spremljen u njoj. 
Taj broj predstavlja 
zadnje poznato stanje obrade i koristi se pri pokretanju programa. */
int procitaj_status() {
    int broj = 0;
    FILE *f = fopen(STATUS_FILE, "r");
    if (f) {
        fscanf(f, "%d", &broj);
        fclose(f);
    }
    return broj;
}

/* Citanje zadnjeg broja iz obrada.txt i racunanje korijena
Čita sve vrijednosti iz datoteke obrada.txt i pronalazi posljednju 
zapisanu vrijednost. Budući da su u datoteci
 spremljeni kvadrati brojeva, računa korijen zadnje vrijednosti 
 kako bi dobio broj od kojeg treba nastaviti obradu. */
int procitaj_zadnji_iz_obrade() {
    FILE *f = fopen(OBRADA_FILE, "r");
    if (!f) return 0;

    int zadnji = 0, trenutni;
    while (fscanf(f, "%d", &trenutni) == 1)
        zadnji = trenutni;
    fclose(f);

    /* Kvadrat broja je zapisan, trebamo korijen da dobijemo originalni broj */
    return (int)round(sqrt((double)zadnji));
}

/* Dodavanje rezultata u obrada.txt 
Otvara datoteku obrada.txt u načinu dodavanja (append) i 
upisuje novu izračunatu vrijednost na kraj datoteke. 
Tako se svi rezultati trajno spremaju bez brisanja prethodnih.*/
void dodaj_u_obradu(int vrijednost) {
    FILE *f = fopen(OBRADA_FILE, "a");
    if (f) {
        fprintf(f, "%d\n", vrijednost);
        fclose(f);
    }
}

/* Obrada (racunanje kvadrata) Predstavlja simulaciju posla koji program obavlja. 
U ovom primjeru računa kvadrat broja i vraća rezultat.*/
int obrada(int broj) {
    return broj * broj;
}

/* Handler za SIGUSR1 - ispis trenutnog broja
Ova funkcija se automatski poziva kada program primi signal SIGUSR1. 
Njezin zadatak je ispisati trenutni broj 
koji se obrađuje kako bi korisnik mogao provjeriti stanje programa. */
void handler_sigusr1(int sig) {
    /* async-signal-safe: write() je sigurno, printf nije */
    char buf[64];
    int len = snprintf(buf, sizeof(buf), "[SIGUSR1] Trenutni broj: %d\n", trenutni_broj);
    write(STDOUT_FILENO, buf, len);
}

/* Handler za SIGTERM - spremi status i izadi 
Poziva se kada program primi signal SIGTERM. 
Sprema trenutni broj u status.txt 
kako bi se obrada mogla nastaviti kasnije, a zatim uredno završava 
rad programa.*/
void handler_sigterm(int sig) {
    char buf[64];
    int len = snprintf(buf, sizeof(buf), "[SIGTERM] Spremam status: %d, zavrsavam.\n", trenutni_broj);
    write(STDOUT_FILENO, buf, len);
    zapisi_status(trenutni_broj);
    _exit(0);
}
/*Glavna funkcija programa. Postavlja signal handlere, čita početno 
stanje iz datoteka i 
pokreće beskonačnu petlju koja obrađuje brojeve, sprema rezultate i
 čeka 5 sekundi između svake obrade.*/
int main() {
    /* stdout unbuffered — bez toga _exit() u signal handleru gubi printf output */
    setvbuf(stdout, NULL, _IONBF, 0);

    /* Postavljanje handlera */
    struct sigaction sa_usr1, sa_term;

    sa_usr1.sa_handler = handler_sigusr1;
    sigemptyset(&sa_usr1.sa_mask);
    sa_usr1.sa_flags = 0;
    sigaction(SIGUSR1, &sa_usr1, NULL);

    sa_term.sa_handler = handler_sigterm;
    sigemptyset(&sa_term.sa_mask);
    sa_term.sa_flags = 0;
    sigaction(SIGTERM, &sa_term, NULL);

    /* SIGINT - zadano ponasanje (prekid), ne maskiramo */

    /* Citanje statusa */
    int broj = procitaj_status();
    printf("Procitano iz status.txt: %d\n", broj);

    if (broj == 0) {
        /* Prethodni run prekinut SIGINT-om - analiza obrada.txt */
        printf("Status je 0 - analiziram obrada.txt za nastavak...\n");
        broj = procitaj_zadnji_iz_obrade();
        printf("Nastavljam od broja: %d\n", broj);
    }

    /* Oznaci da je obrada u tijeku */
    zapisi_status(0);

    printf("Program pokrenut. PID: %d\n", getpid());
    printf("Signali: kill -SIGUSR1 %d | kill -SIGTERM %d | Ctrl+C za SIGINT\n\n",
           getpid(), getpid());

    /* Glavna beskonacna petlja */
    while (1) {
        maskiraj_signale(1);      /* blokiraj signale za kriticni dio */

        broj++;
        trenutni_broj = broj;
        int rezultat = obrada(broj);
        dodaj_u_obradu(rezultat);
        printf("Obradjujem broj: %d  -> kvadrat: %d\n", broj, rezultat);

        maskiraj_signale(0);      /* odblokiraj signale */

        sleep(5);
    }

    return 0;
}
/* Maskiranje signala - blokira signale dok traje kriticni dio 
Ova funkcija služi za privremeno blokiranje ili odblokiranje 
signala SIGUSR1 i SIGTERM. Koristi se tijekom kritičnog dijela 
obrade kako signal ne bi prekinuo program u trenutku kada ažurira
 podatke ili zapisuje u datoteku.*/

void maskiraj_signale(int blokiraj) {
    sigset_t skup;
    sigemptyset(&skup);
    sigaddset(&skup, SIGUSR1);
    sigaddset(&skup, SIGTERM);
    if (blokiraj)
        sigprocmask(SIG_BLOCK, &skup, NULL);
    else
        sigprocmask(SIG_UNBLOCK, &skup, NULL);
}

// kill -SIGUSR1 PID --> ispis trenutnog broja
//kill -SIGTERM PID --> spremi status i zavrsi program
//Ctrl+C --> prekid programa (ne sprema status, ali se ne gubi napredak jer se status.txt ne mijenja)   

/*"Program simulira dugotrajni servis koji računa kvadrate brojeva.
 Rezultate sprema u obrada.txt, a broj do kojeg je stigao u status.txt.
  Pri pokretanju čita status.txt.
   Ako je broj veći od nule, nastavlja od sljedećeg broja. 
   Ako je status 0, znači da je prethodni rad prekinut pa čita zadnji
    kvadrat iz obrada.txt, računa korijen i tako određuje gdje treba
     nastaviti. Tijekom rada u status.txt zapisuje 0 kao oznaku da je
      obrada u tijeku. Na SIGUSR1 ispisuje trenutni broj, 
      na SIGTERM sprema status i uredno završava, a na SIGINT se samo 
      prekida pa pri sljedećem pokretanju mora rekonstruirati stanje iz 
      obrada.txt."*/