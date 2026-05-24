/*
 * =============================================================================
 * rwlock.c — Read-Write Lock com pthread_rwlock_t
 * =============================================================================
 *
 * PROBLEMA:
 *   Um mutex protege um recurso de acessos simultâneos, mas é excessivamente
 *   conservador para recursos que são LIDOS com frequência e ESCRITOS raramente.
 *   Com mutex, mesmo duas leituras simultâneas (que são seguras entre si)
 *   seriam serializadas desnecessariamente, limitando o desempenho.
 *
 * SOLUÇÃO — Read-Write Lock (rwlock):
 *   Permite MULTIPLOS READERS simultâneos OU UM UNICO WRITER exclusivo.
 *
 *   Regras do rwlock:
 *
 *   Estado atual        | Novo reader  | Novo writer
 *   --------------------|--------------|---------------
 *   Nenhum lock         |    OK        |    OK
 *   Readers ativos      |    OK        |    BLOQUEIA
 *   Writer ativo        |    BLOQUEIA  |    BLOQUEIA
 *
 * CENÁRIO:
 *   Cache de configurações de uma aplicação.
 *   - 6 reader threads consultam as configurações frequentemente.
 *   - 2 writer threads atualizam as configurações ocasionalmente.
 *
 * QUANDO USAR:
 *   [+] Leituras muito mais frequentes que escritas
 *   [+] Seção crítica de leitura leva tempo perceptível
 *   [-] Se escritas são tão frequentes quanto leituras -> use mutex simples
 *   [-] Se seção crítica é trivial (< nanosegundos) -> overhead nao compensa
 *
 * COMPILAR:
 *   gcc -Wall -Wextra -pthread -o rwlock rwlock.c
 *   (ou: make)
 *
 * EXECUTAR:
 *   ./rwlock
 * =============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>

/* --- Constantes ----------------------------------------------------------- */

#define NUM_READERS    6
#define NUM_WRITERS    2
#define READER_OPS     5   /* cada reader faz 5 consultas */
#define WRITER_OPS     3   /* cada writer faz 3 atualizações */
#define CONFIG_SIZE   64

/* --- Recurso compartilhado: cache de configurações ----------------------- */

typedef struct {
    char server[CONFIG_SIZE];
    int  port;
    int  timeout_ms;
    int  version;          /* incrementado a cada escrita */
} AppConfig;

static AppConfig global_config = {
    .server     = "localhost",
    .port       = 8080,
    .timeout_ms = 3000,
    .version    = 1,
};

/* --- Read-Write Lock e mutex de print ------------------------------------- */

static pthread_rwlock_t rwlock_config = PTHREAD_RWLOCK_INITIALIZER;
static pthread_mutex_t  mutex_print   = PTHREAD_MUTEX_INITIALIZER;

/* --- Utilitários ---------------------------------------------------------- */

/*
 * Retorna segundos decorridos desde a primeira chamada.
 */
static double timestamp(void)
{
    struct timespec ts;
    static struct timespec start = {0, 0};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if (start.tv_sec == 0) start = ts;
    return (double)(ts.tv_sec  - start.tv_sec) +
           (double)(ts.tv_nsec - start.tv_nsec) / 1e9;
}

/*
 * Imprime uma linha de log de forma sincronizada.
 * Usa um mutex separado para não misturar linhas de threads diferentes.
 */
static void print_sync(const char *fmt, ...)
{
    va_list args;
    pthread_mutex_lock(&mutex_print);
    va_start(args, fmt);
    printf("[t=%.2fs] ", timestamp());
    vprintf(fmt, args);
    va_end(args);
    fflush(stdout);
    pthread_mutex_unlock(&mutex_print);
}

/* --- Funções das threads -------------------------------------------------- */

/*
 * Reader thread: adquire lock de LEITURA compartilhado.
 * Múltiplos readers podem executar este bloco simultaneamente.
 * Bloqueia apenas se um writer estiver com o lock de escrita.
 */
static void *reader(void *arg)
{
    int id = *((int *)arg);
    free(arg);

    for (int op = 0; op < READER_OPS; op++) {
        /* Intervalo aleatório entre consultas */
        usleep((20 + rand() % 80) * 1000);

        /*
         * [RDLOCK] vários readers podem estar aqui ao mesmo tempo.
         * Bloqueia somente se um writer estiver ativo.
         */
        pthread_rwlock_rdlock(&rwlock_config);

        /* -- SECAO CRITICA DE LEITURA -- */
        /* Copia local para não segurar o lock durante o printf */
        AppConfig snapshot = global_config;
        /* -- FIM DA SECAO CRITICA DE LEITURA -- */

        pthread_rwlock_unlock(&rwlock_config);

        print_sync("Reader-%d  read  -> server=%s port=%d timeout=%dms (v%d)\n",
                   id, snapshot.server, snapshot.port,
                   snapshot.timeout_ms, snapshot.version);
    }

    return NULL;
}

/*
 * Writer thread: adquire lock de ESCRITA exclusivo.
 * Bloqueia se QUALQUER outro reader ou writer estiver ativo.
 * Garante que seja a única thread acessando o recurso durante a escrita.
 */
static void *writer(void *arg)
{
    int id = *((int *)arg);
    free(arg);

    /* Configurações de exemplo para alternar nas atualizações */
    const char *servers[]  = { "prod-server-01", "prod-server-02", "staging-server" };
    const int   ports[]    = { 9090, 9091, 8080 };
    const int   timeouts[] = { 5000, 2000, 3000 };

    for (int op = 0; op < WRITER_OPS; op++) {
        /* Writers atualizam com menos frequência que readers */
        usleep((150 + rand() % 200) * 1000);

        print_sync("Writer-%d waiting for write lock...\n", id);

        /*
         * [WRLOCK] exclusivo: bloqueia até que TODOS os readers
         * e outros writers liberem o lock.
         * Nenhuma nova leitura começa enquanto este lock está ativo.
         */
        pthread_rwlock_wrlock(&rwlock_config);

        /* -- SECAO CRITICA DE ESCRITA (exclusiva) -- */
        int idx = (id - 1 + op) % 3;
        strncpy(global_config.server, servers[idx], CONFIG_SIZE - 1);
        global_config.port       = ports[idx];
        global_config.timeout_ms = timeouts[idx];
        global_config.version++;

        AppConfig updated = global_config;
        /* -- FIM DA SECAO CRITICA DE ESCRITA -- */

        pthread_rwlock_unlock(&rwlock_config);

        print_sync("Writer-%d UPDATED -> server=%s port=%d timeout=%dms (v%d)\n",
                   id, updated.server, updated.port,
                   updated.timeout_ms, updated.version);
    }

    return NULL;
}

/* --- Main ----------------------------------------------------------------- */

int main(void)
{
    srand(42);
    timestamp();

    printf("=== Read-Write Lock Demo ===\n");
    printf("Readers: %d  |  Writers: %d\n", NUM_READERS, NUM_WRITERS);
    printf("Readers can run concurrently; writers need exclusive access.\n\n");

    pthread_t readers[NUM_READERS];
    pthread_t writers[NUM_WRITERS];

    for (int i = 0; i < NUM_READERS; i++) {
        int *id = malloc(sizeof(int));
        if (!id) { perror("malloc"); return EXIT_FAILURE; }
        *id = i + 1;
        pthread_create(&readers[i], NULL, reader, id);
    }

    for (int i = 0; i < NUM_WRITERS; i++) {
        int *id = malloc(sizeof(int));
        if (!id) { perror("malloc"); return EXIT_FAILURE; }
        *id = i + 1;
        pthread_create(&writers[i], NULL, writer, id);
    }

    for (int i = 0; i < NUM_READERS; i++) pthread_join(readers[i], NULL);
    for (int i = 0; i < NUM_WRITERS; i++) pthread_join(writers[i], NULL);

    printf("\nFinal config: server=%s port=%d timeout=%dms version=%d\n",
           global_config.server, global_config.port,
           global_config.timeout_ms, global_config.version);

    pthread_rwlock_destroy(&rwlock_config);
    pthread_mutex_destroy(&mutex_print);

    return EXIT_SUCCESS;
}
