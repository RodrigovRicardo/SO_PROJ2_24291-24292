CC = gcc
CFLAGS = -Wall -Wextra -pthread -Iheaders

all: cozinha painel estatisticas

cozinha: src/cozinha.c src/semaphore.c headers/comum.h headers/semaphore.h
	$(CC) $(CFLAGS) src/cozinha.c src/semaphore.c -o cozinha

painel: src/painel.c headers/comum.h
	$(CC) $(CFLAGS) src/painel.c -o painel

estatisticas: src/estatisticas.c src/semaphore.c headers/comum.h headers/semaphore.h
	$(CC) $(CFLAGS) src/estatisticas.c src/semaphore.c -o estatisticas

clean:
	rm -f cozinha painel estatisticas

.PHONY: all clean