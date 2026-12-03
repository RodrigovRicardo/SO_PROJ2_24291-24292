#include <stdio.h>
#include <sys/msg.h>

#include "comum.h"

int main()
{
    int msg_id;
    int total = 0;
    Mensagem msg;

    /* Criar ou abrir a mesma fila da cozinha. */
    msg_id = msgget(CHAVE, IPC_CREAT | 0600);

    if (msg_id == -1) {
        perror("Erro ao abrir a fila");
        return 1;
    }

    printf("Painel a aguardar pratos...\n");

    while (1) {

        /* Esperar por uma mensagem do tipo 1. */
        if (msgrcv(msg_id, &msg,
                   sizeof(msg) - sizeof(msg.mtype),
                   1, 0) == -1) {

            perror("Erro ao receber mensagem");
            return 1;
        }

        /* Terminar quando a cozinha enviar o fim. */
        if (msg.fim == 1) {
            break;
        }

        printf("Pedido %d pronto: %s\n",
               msg.id, msg.prato);

        printf("Hora de conclusao: %s",
               ctime(&msg.conclusao));

        total++;
    }

    /* Remover a fila depois de receber tudo. */
    if (msgctl(msg_id, IPC_RMID, NULL) == -1) {
        perror("Erro ao remover a fila");
        return 1;
    }

    printf("Fim de servico. Total de pratos: %d\n", total);

    return 0;
}