#define _DEFAULT_SOURCE

#include <stdio.h>
#include <unistd.h>
#include <sys/shm.h>

#include "comum.h"
#include "semaphore.h"

int main()
{
    int memoria_id;
    int mutex;
    int terminou;
    int total;
    int fim;

    double tempo_total_ms;
    double media;

    Estatisticas *estatisticas;

    /* Abrir a memoria criada pela cozinha. */
    memoria_id = shmget(CHAVE_MEMORIA,
                       sizeof(Estatisticas),
                       0600);

    if (memoria_id == -1) {
        perror("Erro ao abrir a memoria partilhada");
        return 1;
    }

    /* Ligar a memoria a este processo. */
    estatisticas = shmat(memoria_id, NULL, 0);

    if (estatisticas == (void *)-1) {
        perror("Erro ao ligar a memoria partilhada");
        return 1;
    }

    mutex = estatisticas->mutex;
    terminou = estatisticas->terminou;

    while (1) {

        /* Copiar os dados com protecao do mutex. */
        down(mutex);

        total = estatisticas->total;
        tempo_total_ms = estatisticas->tempo_total_ms;
        fim = estatisticas->fim;

        up(mutex);

        /* Calcular a media. */
        if (total > 0) {
            media = tempo_total_ms / total;
        }
        else {
            media = 0;
        }

        printf("Pratos servidos: %d | Tempo medio: %.2f ms\n",
               total, media);

        fflush(stdout);

        if (fim == 1) {
            break;
        }

        /* Esperar um segundo entre leituras. */
        if (usleep(1000000) == -1) {
            perror("Erro na espera das estatisticas");
            return 1;
        }
    }

    /* Desligar este processo da memoria. */
    if (shmdt(estatisticas) == -1) {
        perror("Erro ao desligar a memoria partilhada");
        return 1;
    }

    /* Avisar a cozinha de que o leitor terminou. */
    up(terminou);

    return 0;
}