/*
 * =============================================================================
 * semaphore.c — Semáforo Contável com sem_t (POSIX)
 * =============================================================================
 *
 * CONCEITO:
 *   Um semáforo é um contador inteiro não-negativo com duas operações atômicas:
 *
 *   sem_wait()  — "P" / "down" / "acquire":
 *       Se o contador > 0, decrementa e continua.
 *       Se o contador = 0, bloqueia a thread até que outra faça sem_post().
 *
 *   sem_post()  — "V" / "up" / "release":
 *       Incrementa o contador e acorda uma thread bloqueada (se houver).
 *
 *   Diferença do mutex: o semáforo conta até N, permitindo que até N threads
 *   acessem o recurso ao mesmo tempo. Um mutex é um semáforo binário (N=1).
 *
 * CENÁRIO:
 *   Um estacionamento com apenas 3 vagas (semáforo inicializado com 3).
 *   10 carros chegam ao mesmo tempo. No máximo 3 entram; os outros esperam.
 *   Conforme um carro sai (sem_post), o próximo entra (sem_wait é liberado).
 *
 *   Semaforo = 3
 *
 *   Car-1 -> sem_wait() -> [2]  enters
 *   Car-2 -> sem_wait() -> [1]  enters
 *   Car-3 -> sem_wait() -> [0]  enters
 *   Car-4 -> sem_wait() -> BLOCKED (no slots)
 *   Car-5 -> sem_wait() -> BLOCKED
 *   ...
 *   Car-1 leaves -> sem_post() -> [1]  Car-4 unblocked -> [0]
 *
 * COMPILAR:
 *   gcc -Wall -Wextra -pthread -o semaphore semaphore.c
 *   (ou: make)
 *
 * EXECUTAR:
 *   ./semaphore
 * =============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>

/* --- Constantes ----------------------------------------------------------- */

#define TOTAL_CARS     10
#define PARKING_SLOTS   3

/* --- Estado compartilhado ------------------------------------------------- */

static sem_t           sem_slots;
static int             cars_inside = 0;
static pthread_mutex_t mutex_display = PTHREAD_MUTEX_INITIALIZER;

/* --- Utilitários ---------------------------------------------------------- */

/*
 * Retorna segundos decorridos desde a primeira chamada.
 * Usado para tornar os logs mais legíveis.
 */
static double timestamp_seconds(void)
{
    struct timespec now;
    static struct timespec start = {0, 0};

    clock_gettime(CLOCK_MONOTONIC, &now);

    if (start.tv_sec == 0 && start.tv_nsec == 0) {
        start = now;
    }

    return (double)(now.tv_sec  - start.tv_sec) +
           (double)(now.tv_nsec - start.tv_nsec) / 1e9;
}

/*
 * Imprime uma linha de log de forma sincronizada para evitar que
 * saídas de threads diferentes se misturem no terminal.
 */
static void log_sync(const char *msg, int car_id)
{
    pthread_mutex_lock(&mutex_display);
    printf("[t=%.2fs] Car-%02d %s (slots used: %d/%d)\n",
           timestamp_seconds(), car_id, msg,
           cars_inside, PARKING_SLOTS);
    fflush(stdout);
    pthread_mutex_unlock(&mutex_display);
}

/* --- Função da thread ----------------------------------------------------- */

/*
 * Simula um carro tentando estacionar:
 *  1. Aguarda uma vaga ficar disponível (sem_wait bloqueia se cheio)
 *  2. Estaciona (incrementa contador, simula tempo no estacionamento)
 *  3. Sai (sem_post libera a vaga para o próximo carro)
 */
static void *car_try_park(void *arg)
{
    int car_id = *((int *)arg);
    free(arg);

    log_sync("arrived, waiting for slot...", car_id);

    /*
     * [sem_wait] decrementa o semáforo:
     *   - Se slots > 0: entra imediatamente.
     *   - Se slots = 0: fica bloqueado aqui até sem_post().
     */
    sem_wait(&sem_slots);

    /* -- SECAO CRITICA: recurso limitado em uso -- */

    pthread_mutex_lock(&mutex_display);
    cars_inside++;
    pthread_mutex_unlock(&mutex_display);

    log_sync("ENTERED parking lot        ", car_id);

    /* Simula o tempo que o carro fica estacionado (100-400 ms) */
    usleep((100 + rand() % 300) * 1000);

    log_sync("LEFT  parking lot          ", car_id);

    pthread_mutex_lock(&mutex_display);
    cars_inside--;
    pthread_mutex_unlock(&mutex_display);

    /* -- FIM DA SECAO CRITICA -- */

    /*
     * [sem_post] incrementa o semáforo (libera uma vaga).
     * Se houver threads bloqueadas em sem_wait(), uma delas será acordada.
     */
    sem_post(&sem_slots);

    return NULL;
}

/* --- Main ----------------------------------------------------------------- */

int main(void)
{
    srand(42);

    printf("=== Semaphore Demo ===\n");
    printf("Total cars: %d  |  Parking slots: %d\n\n",
           TOTAL_CARS, PARKING_SLOTS);

    /*
     * Inicializa o semáforo:
     *   2o argumento = 0        -> semáforo entre threads (não entre processos)
     *   3o argumento = PARKING_SLOTS -> valor inicial do contador
     */
    if (sem_init(&sem_slots, 0, PARKING_SLOTS) != 0) {
        perror("sem_init");
        return EXIT_FAILURE;
    }

    timestamp_seconds(); /* inicializa referência de tempo */

    pthread_t threads[TOTAL_CARS];

    for (int i = 0; i < TOTAL_CARS; i++) {
        int *id = malloc(sizeof(int));
        if (!id) { perror("malloc"); return EXIT_FAILURE; }
        *id = i + 1;

        if (pthread_create(&threads[i], NULL, car_try_park, id) != 0) {
            perror("pthread_create");
            return EXIT_FAILURE;
        }
    }

    for (int i = 0; i < TOTAL_CARS; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("\nAll cars parked and left. Free slots: %d/%d\n",
           PARKING_SLOTS, PARKING_SLOTS);

    sem_destroy(&sem_slots);
    pthread_mutex_destroy(&mutex_display);

    return EXIT_SUCCESS;
}
