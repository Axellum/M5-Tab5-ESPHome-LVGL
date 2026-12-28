/* Compteur de mémoire de la tablette virtuelle (LD_PRELOAD, Linux glibc), pour fuites.py.
 *
 * Remplace malloc et free le temps de compter : TAB5_COMPTEUR nomme un fichier de 16 octets,
 * partagé avec l'essai, où vivent les blocs non rendus puis leurs octets. Un compte exact, à
 * la différence de la mémoire du processus vue par Linux, qui garde ce que le programme a rendu.
 *
 * TAB5_FUITE_TEMOIN=n : le témoin. Une allocation sur n est doublée d'un bloc de 64 octets
 * jamais rendu ; l'essai doit alors échouer, sinon son « aucune fuite » ne prouve rien.
 *
 *     gcc -shared -fPIC -O2 tools/sanitizers/compteur_memoire.c -o compteur.so
 */
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stddef.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

/* Les vraies fonctions, sous les noms que glibc leur garde : pas de dlsym, qui alloue. */
extern void *__libc_malloc(size_t);
extern void *__libc_calloc(size_t, size_t);
extern void *__libc_realloc(void *, size_t);
extern void *__libc_memalign(size_t, size_t);
extern void __libc_free(void *);

typedef struct { long blocs, octets; } Compte;
static Compte avant_partage;            /* avant l'ouverture du fichier */
static Compte *compte = &avant_partage;
static long temoin, appels;

static void ajouter(void *p, long sens) {
    if (p == NULL) return;
    __atomic_add_fetch(&compte->blocs, sens, __ATOMIC_RELAXED);
    __atomic_add_fetch(&compte->octets, sens * (long)malloc_usable_size(p), __ATOMIC_RELAXED);
}

static void *neuf(void *p) {
    ajouter(p, 1);
    if (temoin > 0 && __atomic_add_fetch(&appels, 1, __ATOMIC_RELAXED) % temoin == 0) ajouter(__libc_malloc(64), 1);
    return p;
}

void *malloc(size_t n) { return neuf(__libc_malloc(n)); }
void *calloc(size_t n, size_t t) { return neuf(__libc_calloc(n, t)); }
void *memalign(size_t a, size_t n) { return neuf(__libc_memalign(a, n)); }
void *aligned_alloc(size_t a, size_t n) { return memalign(a, n); }

int posix_memalign(void **p, size_t a, size_t n) {
    void *q = memalign(a, n);
    if (q == NULL) return ENOMEM;
    *p = q;
    return 0;
}

void *realloc(void *p, size_t n) {
    if (p == NULL) return malloc(n);
    const long ancien = (long)malloc_usable_size(p);
    void *q = __libc_realloc(p, n);
    if (q != NULL) __atomic_add_fetch(&compte->octets, (long)malloc_usable_size(q) - ancien, __ATOMIC_RELAXED);
    else if (n == 0) {                  /* realloc(p, 0) rend le bloc */
        __atomic_sub_fetch(&compte->blocs, 1, __ATOMIC_RELAXED);
        __atomic_sub_fetch(&compte->octets, ancien, __ATOMIC_RELAXED);
    }
    return q;
}

void free(void *p) {
    ajouter(p, -1);
    __libc_free(p);
}

__attribute__((constructor)) static void ouvrir(void) {
    const char *t = getenv("TAB5_FUITE_TEMOIN");
    if (t != NULL) temoin = atol(t);
    const char *fichier = getenv("TAB5_COMPTEUR");
    if (fichier == NULL) return;
    const int fd = open(fichier, O_RDWR | O_CREAT, 0600);
    if (fd < 0 || ftruncate(fd, sizeof(Compte)) != 0) abort();
    Compte *partage = mmap(NULL, sizeof(Compte), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (partage == MAP_FAILED) abort();
    *partage = avant_partage;           /* le constructeur tourne avant tout autre fil */
    compte = partage;
    close(fd);
}
