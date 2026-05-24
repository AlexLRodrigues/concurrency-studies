/*
 * =============================================================================
 * barrier.c — Barreira de Sincronização com pthread_barrier_t
 * =============================================================================
 *
 * CONCEITO:
 *   Uma barreira é um ponto de sincronização onde TODAS as threads do grupo
 *   devem chegar antes que QUALQUER UMA possa prosseguir.
 *
 *   Analogia: uma corrida de revezamento onde o próximo corredor só sai
 *   quando TODOS os corredores da fase anterior cruzaram a linha.
 *
 *   pthread_barrier_wait():
 *   - As primeiras N-1 threads que chegam ficam bloqueadas.
 *   - Quando a N-esima thread chega, TODAS são liberadas simultaneamente.
 *   - Retorna PTHREAD_BARRIER_SERIAL_THREAD em exatamente UMA thread
 *     (útil para eleger um "lider" de fase sem mutex adicional).
 *
 * QUANDO USAR:
 *   [+] Computação paralela em fases (cada fase depende do resultado da anterior)
 *   [+] Algoritmos iterativos paralelos (ex: simulacoes, multiplicacao de matrizes)
 *   [+] Garantir que todas as threads inicializaram antes de começar o trabalho
 *   [-] Se threads têm velocidades muito diferentes -> muito tempo de espera
 *
 * CENÁRIO:
 *   Simulação física em 3 fases com 4 threads de trabalho:
 *
 *   Phase 1: cada thread calcula forces sobre sua fatia de particles
 *   --- BARRIER 1: aguarda todas as threads terminarem a Phase 1 ---
 *   Phase 2: cada thread atualiza positions usando as forces calculadas
 *   --- BARRIER 2: aguarda todas as threads terminarem a Phase 2 ---
 *   Phase 3: cada thread coleta local_stats
 *   --- BARRIER 3: thread lider agrega os resultados ---------------
 *   Resultado final consolidado.
 *
 * COMPILAR:
 *   gcc -Wall -Wextra -pthread -lm -o barrier barrier.c
 *   (ou: make)
 *
 * EXECUTAR:
 *   ./barrier
 * =============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <math.h>
#include <time.h>

/* --- Constantes ----------------------------------------------------------- */

#define NUM_THREADS    4
#define NUM_PARTICLES  40   /* divididas igualmente entre as threads */
#define NUM_PHASES     3

/* --- Estado da simulação -------------------------------------------------- */

/*
 * Arrays globais representam o estado das particles.
 * Cada thread trabalha em sua própria fatia; a barrier garante
 * que todos os dados da fase anterior estejam prontos antes de avançar.
 */
static double force[NUM_PARTICLES];           /* calculado na Phase 1 */
static double position[NUM_PARTICLES];        /* atualizado na Phase 2 */
static double local_stats[NUM_THREADS];       /* coletado na Phase 3  */
static double global_result = 0.0;

/* --- Barrier e mutex de print --------------------------------------------- */

static pthread_barrier_t phase_barrier;
static pthread_mutex_t   mutex_print = PTHREAD_MUTEX_INITIALIZER;

/* --- Utilitários ---------------------------------------------------------- */

static double timestamp(void)
{
    struct timespec ts;
    static struct timespec t0 = {0, 0};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if (t0.tv_sec == 0) t0 = ts;
    return (double)(ts.tv_sec - t0.tv_sec) +
           (double)(ts.tv_nsec - t0.tv_nsec) / 1e9;
}

static void log_thread(int thread_id, const char *msg)
{
    pthread_mutex_lock(&mutex_print);
    printf("[t=%.2fs] Thread-%d  %s\n", timestamp(), thread_id, msg);
    fflush(stdout);
    pthread_mutex_unlock(&mutex_print);
}

/* --- Argumentos da thread ------------------------------------------------- */

typedef struct {
    int thread_id;
    int particle_start;   /* índice inicial da fatia desta thread  */
    int particle_end;     /* índice final (exclusivo) da fatia     */
} ThreadArgs;

/* --- Função principal da thread ------------------------------------------- */

/*
 * Cada thread executa as 3 fases para sua fatia de particles.
 * A barrier entre fases garante consistência global dos dados.
 */
static void *thread_simulation(void *arg)
{
    ThreadArgs *a     = (ThreadArgs *)arg;
    int         tid   = a->thread_id;
    int         start = a->particle_start;
    int         end   = a->particle_end;
    char        buf[128];

    /* ====================================================================
     * PHASE 1 -- Calculo de forces
     * Cada thread calcula a force de atração/repulsão das suas particles.
     * Simula custo computacional variável com usleep aleatório.
     * ==================================================================== */

    snprintf(buf, sizeof(buf), "-> Phase 1: computing forces [%d..%d]", start, end - 1);
    log_thread(tid, buf);

    for (int p = start; p < end; p++) {
        /* Força proporcional à raiz do índice da partícula */
        force[p] = sqrt((double)(p + 1)) * 0.5;
        usleep(5000 + rand() % 10000);
    }

    snprintf(buf, sizeof(buf), "<- Phase 1 done. Waiting at barrier...");
    log_thread(tid, buf);

    /*
     * [BARRIER 1]
     * Thread fica bloqueada aqui até que TODAS as NUM_THREADS threads
     * cheguem a este ponto. Sem isso, uma thread poderia usar force[]
     * de particles que outra thread ainda não calculou.
     */
    int rc = pthread_barrier_wait(&phase_barrier);

    if (rc == PTHREAD_BARRIER_SERIAL_THREAD) {
        /* Esta thread foi eleita "lider" desta barrier */
        printf("\n  --- BARRIER 1 released: all forces computed ---\n\n");
        fflush(stdout);
    }

    /* ====================================================================
     * PHASE 2 -- Atualizacao de positions
     * Usa force[] que AGORA está completamente preenchido (garantido
     * pela barrier). Integra as forces para atualizar positions.
     * ==================================================================== */

    snprintf(buf, sizeof(buf), "-> Phase 2: updating positions [%d..%d]", start, end - 1);
    log_thread(tid, buf);

    for (int p = start; p < end; p++) {
        position[p] = position[p] + force[p] * 0.01; /* dx = F * dt */
        usleep(3000 + rand() % 8000);
    }

    snprintf(buf, sizeof(buf), "<- Phase 2 done. Waiting at barrier...");
    log_thread(tid, buf);

    /*
     * [BARRIER 2]
     * Garante que todas as positions foram atualizadas antes de
     * qualquer thread iniciar a coleta de estatísticas.
     */
    rc = pthread_barrier_wait(&phase_barrier);

    if (rc == PTHREAD_BARRIER_SERIAL_THREAD) {
        printf("\n  --- BARRIER 2 released: all positions updated ---\n\n");
        fflush(stdout);
    }

    /* ====================================================================
     * PHASE 3 -- Coleta de local_stats
     * Cada thread calcula a média das positions de sua fatia.
     * O resultado global é agregado pela thread líder após a barrier final.
     * ==================================================================== */

    snprintf(buf, sizeof(buf), "-> Phase 3: collecting stats [%d..%d]", start, end - 1);
    log_thread(tid, buf);

    double local_sum = 0.0;
    for (int p = start; p < end; p++) {
        local_sum += position[p];
        usleep(2000 + rand() % 5000);
    }
    local_stats[tid] = local_sum;

    snprintf(buf, sizeof(buf), "<- Phase 3 done. Local mean = %.4f", local_sum);
    log_thread(tid, buf);

    /*
     * [BARRIER 3]
     * A thread líder agrega os local_stats de todas as threads.
     * Sem esta barrier, a thread líder poderia ler local_stats[]
     * antes de outras threads escreverem seus valores.
     */
    rc = pthread_barrier_wait(&phase_barrier);

    if (rc == PTHREAD_BARRIER_SERIAL_THREAD) {
        printf("\n  --- BARRIER 3 released: all stats collected ---\n\n");
        fflush(stdout);

        /* Thread líder agrega os resultados */
        global_result = 0.0;
        for (int t = 0; t < NUM_THREADS; t++) {
            global_result += local_stats[t];
        }
        global_result /= NUM_PARTICLES;
        printf("  Global mean of positions: %.6f\n\n", global_result);
    }

    free(arg);
    return NULL;
}

/* --- Main ----------------------------------------------------------------- */

int main(void)
{
    srand(42);
    timestamp();

    printf("=== Barrier Demo ===\n");
    printf("Threads: %d  |  Particles: %d  |  Phases: %d\n\n",
           NUM_THREADS, NUM_PARTICLES, NUM_PHASES);

    /* Inicializa positions com 0 */
    for (int i = 0; i < NUM_PARTICLES; i++) {
        position[i] = 0.0;
    }

    /*
     * Inicializa a barrier para NUM_THREADS threads.
     * pthread_barrier_wait() precisa ser chamado NUM_THREADS vezes
     * antes de liberar qualquer thread.
     */
    if (pthread_barrier_init(&phase_barrier, NULL, NUM_THREADS) != 0) {
        perror("pthread_barrier_init");
        return EXIT_FAILURE;
    }

    pthread_t threads[NUM_THREADS];
    int particles_per_thread = NUM_PARTICLES / NUM_THREADS;

    for (int t = 0; t < NUM_THREADS; t++) {
        ThreadArgs *args = malloc(sizeof(ThreadArgs));
        if (!args) { perror("malloc"); return EXIT_FAILURE; }

        args->thread_id     = t;
        args->particle_start = t * particles_per_thread;
        args->particle_end   = (t == NUM_THREADS - 1)
                               ? NUM_PARTICLES                    /* última thread pega o resto */
                               : (t + 1) * particles_per_thread;

        if (pthread_create(&threads[t], NULL, thread_simulation, args) != 0) {
            perror("pthread_create");
            return EXIT_FAILURE;
        }
    }

    for (int t = 0; t < NUM_THREADS; t++) {
        pthread_join(threads[t], NULL);
    }

    printf("Simulation done. Global result = %.6f\n", global_result);

    pthread_barrier_destroy(&phase_barrier);
    pthread_mutex_destroy(&mutex_print);

    return EXIT_SUCCESS;
}
