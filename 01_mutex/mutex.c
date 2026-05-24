/*
 * =============================================================================
 * mutex.c — Exclusão Mútua com pthread_mutex_t
 * =============================================================================
 *
 * PROBLEMA:
 *   Quando múltiplas threads lêem, modificam e escrevem uma variável
 *   compartilhada ao mesmo tempo, ocorre uma "race condition" (corrida).
 *   O resultado final é imprevisível porque a ordem das operações não é
 *   garantida.
 *
 * SOLUÇÃO:
 *   Um mutex (MUTual EXclusion lock) garante que apenas UMA thread por vez
 *   execute uma "seção crítica" — o trecho de código que acessa o recurso
 *   compartilhado. As outras threads ficam bloqueadas até o lock ser liberado.
 *
 * FLUXO:
 *
 *   Thread A          Thread B          Variavel
 *   ---------         ---------         --------
 *   lock()            tenta lock()      (bloqueada)
 *   le valor   ->     (esperando...)    100
 *   soma 1            (esperando...)    --
 *   escreve    ->     (esperando...)    101
 *   unlock()          lock() OK         101
 *                     le valor   ->     101
 *                     soma 1            --
 *                     escreve    ->     102
 *                     unlock()          102  [OK] resultado correto
 *
 * COMPILAR:
 *   gcc -Wall -Wextra -pthread -o mutex mutex.c
 *   (ou: make)
 *
 * EXECUTAR:
 *   ./mutex
 * =============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

/* --- Constantes ----------------------------------------------------------- */

#define NUM_THREADS          8
#define INCREMENTS_PER_THREAD 100000

/* --- Estado compartilhado ------------------------------------------------- */

/*
 * Este contador é acessado por todas as threads simultaneamente.
 * Sem proteção, o valor final será menor do que o esperado porque
 * operações de leitura-modificação-escrita são interrompidas entre si.
 */
static long counter_unprotected = 0;
static long counter_with_mutex  = 0;

/* O mutex protege counter_with_mutex. */
static pthread_mutex_t mutex_counter = PTHREAD_MUTEX_INITIALIZER;

/* --- Funções das threads -------------------------------------------------- */

/*
 * Incrementa o contador SEM qualquer proteção.
 * Demonstra a race condition: o resultado final será errado.
 */
static void *thread_increment_unprotected(void *arg)
{
    (void)arg;

    for (int i = 0; i < INCREMENTS_PER_THREAD; i++) {
        /*
         * [SECAO CRITICA SEM PROTECAO]
         *
         * Esta operação parece simples, mas em assembly são três passos:
         *   1. Carregar o valor da memória para um registrador
         *   2. Somar 1 ao registrador
         *   3. Escrever o registrador de volta na memória
         *
         * Outra thread pode ser escalonada entre qualquer um desses passos,
         * causando a perda de incrementos.
         */
        counter_unprotected++;
    }

    return NULL;
}

/*
 * Incrementa o contador COM proteção de mutex.
 * Garante que o resultado final seja exatamente
 * NUM_THREADS * INCREMENTS_PER_THREAD.
 */
static void *thread_increment_with_mutex(void *arg)
{
    (void)arg;

    for (int i = 0; i < INCREMENTS_PER_THREAD; i++) {
        /*
         * [LOCK] apenas uma thread passa daqui por vez.
         * As outras ficam suspensas até pthread_mutex_unlock() ser chamado.
         */
        pthread_mutex_lock(&mutex_counter);

        /* -- SECAO CRITICA -- */
        counter_with_mutex++;
        /* -- FIM DA SECAO CRITICA -- */

        /*
         * [UNLOCK] libera o mutex para a próxima thread.
         * REGRA: sempre libere o mesmo mutex que você travou,
         * sempre no mesmo escopo/função.
         */
        pthread_mutex_unlock(&mutex_counter);
    }

    return NULL;
}

/* --- Utilitários ---------------------------------------------------------- */

/*
 * Cria 'num_threads' threads executando 'func', aguarda todas terminarem.
 * Aborta o programa em caso de erro.
 */
static void run_threads(void *(*func)(void *), int num_threads)
{
    pthread_t threads[NUM_THREADS];

    for (int i = 0; i < num_threads; i++) {
        if (pthread_create(&threads[i], NULL, func, NULL) != 0) {
            perror("pthread_create");
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < num_threads; i++) {
        pthread_join(threads[i], NULL);
    }
}

/* --- Main ----------------------------------------------------------------- */

int main(void)
{
    const long expected_result = (long)NUM_THREADS * INCREMENTS_PER_THREAD;

    printf("=== Mutex Demo ===\n");
    printf("Threads: %d  |  Increments per thread: %d\n",
           NUM_THREADS, INCREMENTS_PER_THREAD);
    printf("Expected result: %ld\n\n", expected_result);

    /* -- Teste 1: sem proteção (demonstra a race condition) -- */
    printf("[1] Without protection (race condition)...\n");
    run_threads(thread_increment_unprotected, NUM_THREADS);
    printf("    Result   : %ld\n", counter_unprotected);
    printf("    Lost increments: %ld  <- lost due to race!\n\n",
           expected_result - counter_unprotected);

    /* -- Teste 2: com mutex (resultado correto garantido) -- */
    printf("[2] With mutex...\n");
    run_threads(thread_increment_with_mutex, NUM_THREADS);
    printf("    Result   : %ld\n", counter_with_mutex);
    printf("    Correct? %s\n\n",
           counter_with_mutex == expected_result ? "[OK] YES" : "[FAIL] NO");

    /* Boa prática: destruir o mutex ao final, mesmo que estático */
    pthread_mutex_destroy(&mutex_counter);

    return EXIT_SUCCESS;
}
