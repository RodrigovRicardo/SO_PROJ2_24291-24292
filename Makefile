CC = gcc
CFLAGS = -Wall -Wextra -pthread -Iheaders

all: cozinha painel

cozinha: src/cozinha.c src/semaphore.c headers/comum.h headers/semaphore.h
	$(CC) $(CFLAGS) src/cozinha.c src/semaphore.c -o cozinha

painel: src/painel.c headers/comum.h
	$(CC) $(CFLAGS) src/painel.c -o painel

clean:
	rm -f cozinha painel

.PHONY: all clean