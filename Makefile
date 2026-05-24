# =============================================================================
# Makefile raiz — Concurrency Studies in C
# =============================================================================
#
# Delega para o Makefile de cada subpasta.
#
# Uso:
#   make            -> compila todos os exemplos
#   make run_all    -> compila e executa todos em sequência
#   make clean      -> limpa todos os binários
#
#   Para compilar/rodar um caso específico, entre na subpasta:
#     cd 01_mutex && make run
# =============================================================================

SUBDIRS = \
	01_mutex \
	02_semaphore \
	03_condition_variable \
	04_rwlock \
	05_barrier

.PHONY: all run_all clean $(SUBDIRS)

all: $(SUBDIRS)

$(SUBDIRS):
	$(MAKE) -C $@

run_all:
	@for dir in $(SUBDIRS); do \
		echo ""; \
		echo "========================================"; \
		echo "  Executando: $$dir"; \
		echo "========================================"; \
		$(MAKE) -C $$dir run; \
	done

clean:
	@for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done
	@echo "Todos os binarios removidos."
