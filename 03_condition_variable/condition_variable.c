/*
 * =============================================================================
 * condition_variable.c — Variável de Condição com pthread_cond_t
 * =============================================================================
 *
 * PROBLEMA:
 *   Dois tipos de threads precisam se coordenar:
 *   - Producer: gera itens e coloca num buffer.
 *   - Consumer: retira itens do buffer e os processa.
 *
 *   Condições que exigem espera:
 *   - Buffer CHEIO  -> producer deve esperar um consumer esvaziar uma vaga.
 *   - Buffer VAZIO  -> consumer deve esperar um producer colocar um item.
 *
 * POR QUE NAO USAR SO MUTEX?
 *   O producer poderia fazer busy-wait (checar em loop), desperdiçando CPU.
 *   A variável de condição permite suspender a thread até que a condição mude,
 *   sem gastar ciclos de CPU enquanto espera.
 *
 * COMO FUNCIONA pthread_cond_wait(cond, mutex):
 *   1. Libera atomicamente o mutex (outra thread pode modificar o estado).
 *   2. Suspende a thread atual.
 *   3. Quando acordada por pthread_cond_signal/broadcast, retoma o mutex.
 *   4. Retorna com o mutex travado -> pode ler/verificar o estado com segurança.
 *
 *   REGRA: sempre checar a condição em um loop (while), nunca em if,
 *   porque pode ocorrer "spurious wakeup" (acordar sem ser sinalizado).
 *
 * CENÁRIO:
 *   Buffer circular de 5 posições.
 *   2 producers geram 8 itens cada = 16 itens no total.
 *   3 consumers consomem todos os 16 itens.
 *
 * COMPILAR:
 *   gcc -Wall -Wextra -pthread -o condition_variable condition_variable.c
 *   (ou: make)
 *
 * EXECUTAR:
 *   ./condition_variable
 * =============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

/* --- Constantes ----------------------------------------------------------- */

#define BUFFER_CAPACITY    5
#define NUM_PRODUCERS      2
#define NUM_CONSUMERS      3
#define ITEMS_PER_PRODUCER 8

/* --- Buffer compartilhado ------------------------------------------------- */

/*
 * Buffer circular (fila FIFO) com capacidade fixa.
 * Todos os campos são protegidos pelo mesmo mutex.
 */
typedef struct {
    int  data[BUFFER_CAPACITY];
    int  head;            /* índice do próximo item a consumir   */
    int  tail;            /* índice do próximo slot para inserir */
    int  count;           /* itens atualmente no buffer          */
    int  items_remaining; /* quantos itens ainda serão produzidos */
} CircularBuffer;

static CircularBuffer buffer = {
    .head            = 0,
    .tail            = 0,
    .count           = 0,
    .items_remaining = NUM_PRODUCERS * ITEMS_PER_PRODUCER,
};

/* --- Primitivas de sincronização ------------------------------------------ */

static pthread_mutex_t mutex_buffer  = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  cond_not_full = PTHREAD_COND_INITIALIZER; /* sinalizada quando buffer deixa de estar cheio */
static pthread_cond_t  cond_not_empty = PTHREAD_COND_INITIALIZER; /* sinalizada quando buffer deixa de estar vazio */

/* --- Operações no buffer (sempre chamadas com mutex travado) --------------- */

/*
 * Insere 'value' no buffer circular.
 * Pré-condição: buffer.count < BUFFER_CAPACITY.
 */
static void buffer_insert(int value)
{
    buffer.data[buffer.tail] = value;
    buffer.tail = (buffer.tail + 1) % BUFFER_CAPACITY;
    buffer.count++;
}

/*
 * Remove e retorna o próximo item do buffer circular.
 * Pré-condição: buffer.count > 0.
 */
static int buffer_remove(void)
{
    int value = buffer.data[buffer.head];
    buffer.head = (buffer.head + 1) % BUFFER_CAPACITY;
    buffer.count--;
    return value;
}

/* --- Funções das threads -------------------------------------------------- */

/*
 * Producer: gera ITEMS_PER_PRODUCER números e os coloca no buffer.
 * Bloqueia em cond_not_full enquanto o buffer estiver cheio.
 */
static void *producer(void *arg)
{
    int producer_id = *((int *)arg);
    free(arg);

    for (int i = 0; i < ITEMS_PER_PRODUCER; i++) {
        int item = producer_id * 100 + i; /* ex: producer 1 gera 100, 101, 102... */

        /* Simula tempo de produção */
        usleep((50 + rand() % 100) * 1000);

        pthread_mutex_lock(&mutex_buffer);

        /*
         * [ESPERA] buffer cheio.
         *
         * REGRA DO WHILE: re-verifica a condição após acordar.
         * Protege contra spurious wakeups e contra outra thread
         * ter consumido o espaço antes desta.
         */
        while (buffer.count == BUFFER_CAPACITY) {
            printf("[Producer-%d] Buffer full (%d/%d). Waiting...\n",
                   producer_id, buffer.count, BUFFER_CAPACITY);
            pthread_cond_wait(&cond_not_full, &mutex_buffer);
        }

        buffer_insert(item);
        printf("[Producer-%d] Inserted item %d  (buffer: %d/%d)\n",
               producer_id, item, buffer.count, BUFFER_CAPACITY);

        /*
         * Acorda UM consumer que esteja esperando em cond_not_empty.
         * (Use pthread_cond_broadcast para acordar TODOS.)
         */
        pthread_cond_signal(&cond_not_empty);

        pthread_mutex_unlock(&mutex_buffer);
    }

    return NULL;
}

/*
 * Consumer: retira itens do buffer e os processa (imprime).
 * Bloqueia em cond_not_empty enquanto o buffer estiver vazio.
 */
static void *consumer(void *arg)
{
    int consumer_id = *((int *)arg);
    free(arg);

    while (1) {
        pthread_mutex_lock(&mutex_buffer);

        /*
         * [ESPERA] buffer vazio, mas ainda há itens a serem produzidos.
         * Re-verifica a condição a cada vez que acordar (regra do while).
         */
        while (buffer.count == 0 && buffer.items_remaining > 0) {
            printf("[Consumer-%d] Buffer empty. Waiting...\n", consumer_id);
            pthread_cond_wait(&cond_not_empty, &mutex_buffer);
        }

        /* Condição de saída: buffer vazio E nenhum item mais será produzido. */
        if (buffer.count == 0 && buffer.items_remaining == 0) {
            pthread_mutex_unlock(&mutex_buffer);
            break;
        }

        int item = buffer_remove();
        buffer.items_remaining--;

        printf("[Consumer-%d] Consumed item %d  (buffer: %d/%d, remaining: %d)\n",
               consumer_id, item,
               buffer.count, BUFFER_CAPACITY,
               buffer.items_remaining);

        /* Acorda UM producer esperando em cond_not_full. */
        pthread_cond_signal(&cond_not_full);

        /*
         * Se este foi o último item, acorda todos os consumers para que
         * possam verificar a condição de saída e encerrar.
         */
        if (buffer.items_remaining == 0) {
            pthread_cond_broadcast(&cond_not_empty);
        }

        pthread_mutex_unlock(&mutex_buffer);

        /* Simula tempo de processamento */
        usleep((80 + rand() % 120) * 1000);
    }

    printf("[Consumer-%d] Done.\n", consumer_id);
    return NULL;
}

/* --- Main ----------------------------------------------------------------- */

int main(void)
{
    srand(42);

    const int total_items = NUM_PRODUCERS * ITEMS_PER_PRODUCER;

    printf("=== Condition Variable Demo ===\n");
    printf("Producers: %d  |  Consumers: %d  |  Buffer: %d  |  Total items: %d\n\n",
           NUM_PRODUCERS, NUM_CONSUMERS, BUFFER_CAPACITY, total_items);

    pthread_t producers[NUM_PRODUCERS];
    pthread_t consumers[NUM_CONSUMERS];

    /* Cria consumers primeiro (estarão esperando quando os producers iniciarem) */
    for (int i = 0; i < NUM_CONSUMERS; i++) {
        int *id = malloc(sizeof(int));
        if (!id) { perror("malloc"); return EXIT_FAILURE; }
        *id = i + 1;
        pthread_create(&consumers[i], NULL, consumer, id);
    }

    for (int i = 0; i < NUM_PRODUCERS; i++) {
        int *id = malloc(sizeof(int));
        if (!id) { perror("malloc"); return EXIT_FAILURE; }
        *id = i + 1;
        pthread_create(&producers[i], NULL, producer, id);
    }

    for (int i = 0; i < NUM_PRODUCERS; i++) pthread_join(producers[i], NULL);
    for (int i = 0; i < NUM_CONSUMERS; i++) pthread_join(consumers[i], NULL);

    printf("\nAll %d items produced and consumed.\n", total_items);

    pthread_mutex_destroy(&mutex_buffer);
    pthread_cond_destroy(&cond_not_full);
    pthread_cond_destroy(&cond_not_empty);

    return EXIT_SUCCESS;
}
