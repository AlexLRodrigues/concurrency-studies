# Concurrency Studies in C

Exemplos práticos de ferramentas de paralelismo usando **pthreads (POSIX)** em C.
Cada arquivo é independente, bem comentado e focado em um único conceito — ideal para estudo progressivo.

---

## Pré-requisitos

- GCC (ou Clang compatível com C11)
- Linux ou macOS (qualquer sistema com suporte a POSIX threads)
- `libpthread` e `libm` (geralmente já disponíveis)

```bash
# Verificar se gcc está instalado
gcc --version
```

---

## Como compilar e executar

```bash
# Compila todos os exemplos de uma vez
make

# Compila e executa um exemplo específico
make run_01_mutex
make run_02_semaphore
make run_03_condition_variable
make run_04_rwlock
make run_05_barrier

# Compila e executa todos em sequência
make run_all

# Remove os binários gerados
make clean
```

Ou compile manualmente:

```bash
gcc -Wall -Wextra -std=c11 -pthread -lm -o 01_mutex 01_mutex.c
```

---

## Estrutura do projeto

```
concurrency-studies/
├── 01_mutex.c               # Exclusão mútua — race condition e sua correção
├── 02_semaphore.c           # Semáforo contável — controle de recursos limitados
├── 03_condition_variable.c  # Variável de condição — produtor/consumidor
├── 04_rwlock.c              # Read-Write Lock — leitores simultâneos, escritor exclusivo
├── 05_barrier.c             # Barreira — sincronização entre fases de computação
├── Makefile
└── README.md
```

---

## Exemplos

### 01 — Mutex (`pthread_mutex_t`)

**Problema:** múltiplas threads incrementando um contador compartilhado causam *race condition* — o resultado final é menor do que o esperado porque operações de leitura-modificação-escrita se sobrepõem.

**Solução:** o mutex garante que apenas uma thread por vez execute a seção crítica. As demais ficam bloqueadas em `pthread_mutex_lock()` até que a thread ativa chame `pthread_mutex_unlock()`.

```
Sem mutex  → resultado: 743.218  (esperado: 800.000) ← incrementos perdidos
Com mutex  → resultado: 800.000  ✓
```

**API principal:** `pthread_mutex_lock()` / `pthread_mutex_unlock()`

---

### 02 — Semáforo (`sem_t`)

**Problema:** um recurso tem capacidade limitada (ex: 3 vagas de estacionamento) e várias threads (10 carros) competem por ele.

**Solução:** o semáforo é um contador inteiro não-negativo. `sem_wait()` decrementa — bloqueando se chegar a zero. `sem_post()` incrementa — desbloqueando a próxima thread em espera.

```
Diferença do mutex: o semáforo conta até N (binário quando N=1).
Use mutex para exclusão mútua; semáforo para controle de capacidade.
```

**API principal:** `sem_init()` / `sem_wait()` / `sem_post()` / `sem_destroy()`

---

### 03 — Variável de Condição (`pthread_cond_t`)

**Problema:** produtores e consumidores compartilham um buffer com capacidade finita. Produtores devem pausar quando cheio; consumidores quando vazio — sem *busy-wait* (loop desperdiçando CPU).

**Solução:** a variável de condição suspende a thread E libera o mutex atomicamente. Quando a condição muda, outra thread sinaliza (`signal`) ou acorda todas (`broadcast`).

> **Regra obrigatória:** sempre checar a condição em `while`, nunca em `if` — o sistema operacional pode acordar uma thread sem ela ter sido sinalizada (*spurious wakeup*).

**API principal:** `pthread_cond_wait()` / `pthread_cond_signal()` / `pthread_cond_broadcast()`

---

### 04 — Read-Write Lock (`pthread_rwlock_t`)

**Problema:** um recurso é lido com frequência e escrito raramente. Usar mutex serializa até as leituras, que são seguras entre si — gargalo desnecessário.

**Solução:** o rwlock permite múltiplos leitores simultâneos. Um escritor exige acesso exclusivo (bloqueia leitores e outros escritores).

```
Estado do lock    | Novo leitor | Novo escritor
─────────────────────────────────────────────────
Nenhum lock       |    OK       |    OK
Leitores ativos   |    OK ✓     |    BLOQUEIA
Escritor ativo    |  BLOQUEIA   |    BLOQUEIA
```

**API principal:** `pthread_rwlock_rdlock()` / `pthread_rwlock_wrlock()` / `pthread_rwlock_unlock()`

---

### 05 — Barreira (`pthread_barrier_t`)

**Problema:** uma computação paralela tem múltiplas fases onde cada fase depende dos resultados completos da anterior. Uma thread mais rápida não pode avançar para a Fase 2 enquanto outras ainda estão na Fase 1.

**Solução:** a barreira bloqueia cada thread que chega até que todas as N threads do grupo tenham chegado. Quando a última chega, todas são liberadas simultaneamente.

```
Thread-0 ──── Fase 1 ────────┐
Thread-1 ── Fase 1 ──────────┤ BARREIRA → todas avançam juntas → Fase 2
Thread-2 ────── Fase 1 ──────┤
Thread-3 ─ Fase 1 ───────────┘
```

`pthread_barrier_wait()` retorna `PTHREAD_BARRIER_SERIAL_THREAD` em exatamente uma thread — útil para eleger um "líder" que agrega resultados sem mutex adicional.

**API principal:** `pthread_barrier_init()` / `pthread_barrier_wait()` / `pthread_barrier_destroy()`

---

## Comparativo rápido

| Primitiva           | Quando usar                                          | N simultâneos |
|---------------------|------------------------------------------------------|:-------------:|
| `pthread_mutex_t`   | Seção crítica com acesso exclusivo                   | 1             |
| `sem_t`             | Controlar acesso a N recursos idênticos              | N             |
| `pthread_cond_t`    | Esperar uma condição mudar (sempre junto com mutex)  | —             |
| `pthread_rwlock_t`  | Leituras frequentes, escritas raras                  | N leitores    |
| `pthread_barrier_t` | Sincronizar fases de computação paralela             | —             |

---

## Boas práticas demonstradas nos exemplos

- Sempre verificar o retorno de `pthread_create`, `sem_init`, etc.
- Liberar recursos com `_destroy()` ao final (`mutex_destroy`, `sem_destroy`, etc.)
- Manter seções críticas curtas — fazer cópias locais dentro do lock e processar fora
- Usar `while` (não `if`) em `pthread_cond_wait()` para re-checar a condição
- Passar argumentos às threads via `malloc` + `free` dentro da thread (evita stack compartilhada)
- Separar o mutex de exibição do mutex de dados para não misturar responsabilidades

---

## Referências

- [POSIX Threads Programming — Lawrence Livermore](https://hpc-tutorials.llnl.gov/posix/)
- `man 7 pthreads` — página de manual completa no Linux
- `man sem_overview` — semáforos POSIX
