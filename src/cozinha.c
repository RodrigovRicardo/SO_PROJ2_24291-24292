#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <time.h>

#include "comum.h"
#include "semaphore.h"

/* Fila circular. */
Pedido *fila;
int entrada = 0;
int saida = 0;
int capacidade;

/* Identificadores dos recursos. */
int livres;
int ocupados;
int fogoes;
int mutex;
int msg_id;

/* Memoria partilhada das estatisticas. */
int memoria_id;
Estatisticas *estatisticas;

FILE *ficheiro;
int num_cozinheiros;
int total = 0;


/* Mostrar um evento com a hora atual. */
void registar(const char *evento, int cozinheiro, int pedido)
{
    time_t agora;
    struct tm hora;
    char texto[9];

    agora = time(NULL);

    if (agora == (time_t)-1) {
        perror("Erro ao obter a hora");
        exit(1);
    }

    if (localtime_r(&agora, &hora) == NULL) {
        perror("Erro ao converter a hora");
        exit(1);
    }

    if (strftime(texto, sizeof(texto), "%H:%M:%S", &hora) == 0) {
        fprintf(stderr, "Erro ao formatar a hora\n");
        exit(1);
    }

    printf("[%s] %s | cozinheiro=%d pedido=%d\n",
           texto, evento, cozinheiro, pedido);
}


/* Colocar um pedido na fila circular. */
void colocar(Pedido pedido)
{
    down(livres);

    down(mutex);

    fila[entrada] = pedido;
    entrada = (entrada + 1) % capacidade;

    if (pedido.id != -1) {
        registar("Pedido recebido na fila", 0, pedido.id);
    }

    up(mutex);

    up(ocupados);
}


/* Retirar um pedido da fila circular. */
Pedido retirar(void)
{
    Pedido pedido;

    down(ocupados);

    down(mutex);

    pedido = fila[saida];
    saida = (saida + 1) % capacidade;

    up(mutex);

    up(livres);

    return pedido;
}


/* Ler os pedidos do ficheiro. */
void *rececionista(void *ptr)
{
    (void)ptr;

    char linha[200];
    Pedido pedido = {0};
    int i;

    while (fgets(linha, sizeof(linha), ficheiro) != NULL) {

        if (sscanf(linha, "%d;%99[^;];%d",
                   &pedido.id,
                   pedido.prato,
                   &pedido.tempo_ms) != 3) {

            printf("Linha de pedido invalida.\n");
        }
        else if (pedido.id <= 0 || pedido.tempo_ms < 0) {

            printf("Numero ou tempo do pedido invalido.\n");
        }
        else {

            colocar(pedido);
        }
    }

    if (ferror(ficheiro)) {
        perror("Erro a ler o ficheiro");
    }

    /* Um pedido de terminacao por cozinheiro. */
    pedido.id = -1;

    for (i = 0; i < num_cozinheiros; i++) {
        colocar(pedido);
    }

    return NULL;
}


/* Preparar os pedidos e enviar os pratos ao painel. */
void *cozinheiro(void *ptr)
{
    int id = *(int *)ptr;
    Pedido pedido;
    Mensagem msg = {0};

    struct timespec inicio_preparacao;
    struct timespec fim_preparacao;
    double tempo_real_ms;

    while (1) {

        pedido = retirar();

        if (pedido.id == -1) {
            break;
        }

        down(fogoes);

        registar("Fogao reservado", id, pedido.id);
        registar("Inicio da preparacao", id, pedido.id);

        /* Medir o inicio da preparacao. */
        if (clock_gettime(CLOCK_MONOTONIC,
                          &inicio_preparacao) == -1) {

            perror("Erro ao obter o inicio da preparacao");
            exit(1);
        }

        usleep(pedido.tempo_ms * 1000);

        /* Medir o fim da preparacao. */
        if (clock_gettime(CLOCK_MONOTONIC,
                          &fim_preparacao) == -1) {

            perror("Erro ao obter o fim da preparacao");
            exit(1);
        }

        /* Converter a duracao para milissegundos. */
        tempo_real_ms =
            (fim_preparacao.tv_sec -
             inicio_preparacao.tv_sec) * 1000.0 +
            (fim_preparacao.tv_nsec -
             inicio_preparacao.tv_nsec) / 1000000.0;

        registar("Fim da preparacao", id, pedido.id);
        registar("Fogao libertado", id, pedido.id);

        up(fogoes);

        /* Enviar o prato pronto ao painel. */
        msg.mtype = 1;
        msg.fim = 0;
        msg.id = pedido.id;
        strcpy(msg.prato, pedido.prato);
        msg.conclusao = time(NULL);

        if (msgsnd(msg_id, &msg,
                   sizeof(msg) - sizeof(msg.mtype), 0) == -1) {

            perror("Erro ao enviar o prato");
            exit(1);
        }

        /* Atualizar o contador da cozinha. */
        down(mutex);

        total++;

        up(mutex);

        /* Atualizar os dados na memoria partilhada. */
        down(estatisticas->mutex);

        estatisticas->total++;
        estatisticas->tempo_total_ms += tempo_real_ms;

        up(estatisticas->mutex);

        registar("Prato enviado para o painel", id, pedido.id);
    }

    return NULL;
}

int main(int argc, char *argv[])
{
    int i;
    int erro;
    int num_fogoes;

    pthread_t thread_rececionista;
    pthread_t *threads_cozinheiros;
    int *ids;

    Mensagem fim = {0};

    /* 1. Verificar os argumentos. */
    if (argc != 5) {
        printf("Uso: %s ficheiro cozinheiros capacidade fogoes\n",
               argv[0]);
        return 1;
    }

    num_cozinheiros = atoi(argv[2]);
    capacidade = atoi(argv[3]);
    num_fogoes = atoi(argv[4]);

    if (num_cozinheiros <= 0 ||
        capacidade <= 0 ||
        num_fogoes <= 0) {

        printf("Os numeros devem ser positivos.\n");
        return 1;
    }

    /* 2. Abrir o ficheiro de pedidos. */
    ficheiro = fopen(argv[1], "r");

    if (ficheiro == NULL) {
        perror("Erro ao abrir o ficheiro");
        return 1;
    }

    /* 3. Reservar memoria. */
    fila = malloc(capacidade * sizeof(Pedido));

    threads_cozinheiros =
        malloc(num_cozinheiros * sizeof(pthread_t));

    ids = malloc(num_cozinheiros * sizeof(int));

    if (fila == NULL ||
        threads_cozinheiros == NULL ||
        ids == NULL) {

        perror("Erro ao reservar memoria");

        free(fila);
        free(threads_cozinheiros);
        free(ids);
        fclose(ficheiro);

        return 1;
    }

    for (i = 0; i < num_cozinheiros; i++) {
        ids[i] = i + 1;
    }

    /* 4. Criar ou abrir a fila de mensagens. */
    msg_id = msgget(CHAVE, IPC_CREAT | 0600);

    if (msg_id == -1) {
        perror("Erro ao criar a fila de mensagens");

        free(fila);
        free(threads_cozinheiros);
        free(ids);
        fclose(ficheiro);

        return 1;
    }

    /* 5. Criar os semaforos e o mutex da fila. */
    livres = create_semaphore(IPC_PRIVATE);
    ocupados = create_semaphore(IPC_PRIVATE);
    fogoes = create_semaphore(IPC_PRIVATE);

    mutex = create_mutex(IPC_PRIVATE);

    /* 6. Criar ou abrir a memoria partilhada. */
    memoria_id = shmget(CHAVE_MEMORIA,
                       sizeof(Estatisticas),
                       IPC_CREAT | 0600);

    if (memoria_id == -1) {
        perror("Erro ao criar a memoria partilhada");
        exit(1);
    }

    /* Ligar a memoria ao processo cozinha. */
    estatisticas = shmat(memoria_id, NULL, 0);

    if (estatisticas == (void *)-1) {
        perror("Erro ao ligar a memoria partilhada");

        if (shmctl(memoria_id, IPC_RMID, NULL) == -1) {
            perror("Erro ao remover a memoria partilhada");
        }

        exit(1);
    }

    /* Inicializar as estatisticas. */
    estatisticas->total = 0;
    estatisticas->tempo_total_ms = 0;
    estatisticas->fim = 0;

    /* Criar o mutex das estatisticas com semaphore.c/h. */
    estatisticas->mutex = create_mutex(IPC_PRIVATE);

    /* 7. Inicializar os semaforos contadores. */
    for (i = 0; i < capacidade; i++) {
        up(livres);
    }

    for (i = 0; i < num_fogoes; i++) {
        up(fogoes);
    }

    /* 8. Criar os cozinheiros. */
    for (i = 0; i < num_cozinheiros; i++) {

        erro = pthread_create(&threads_cozinheiros[i], NULL,
                              cozinheiro, &ids[i]);

        if (erro != 0) {
            fprintf(stderr, "Erro ao criar cozinheiro: %s\n",
                    strerror(erro));
            exit(1);
        }
    }

    /* 9. Criar o rececionista. */
    erro = pthread_create(&thread_rececionista, NULL,
                          rececionista, NULL);

    if (erro != 0) {
        fprintf(stderr, "Erro ao criar rececionista: %s\n",
                strerror(erro));
        exit(1);
    }

    /* 10. Esperar pelo rececionista. */
    erro = pthread_join(thread_rececionista, NULL);

    if (erro != 0) {
        fprintf(stderr, "Erro ao esperar pelo rececionista: %s\n",
                strerror(erro));
        exit(1);
    }

    /* 11. Esperar por todos os cozinheiros. */
    for (i = 0; i < num_cozinheiros; i++) {

        erro = pthread_join(threads_cozinheiros[i], NULL);

        if (erro != 0) {
            fprintf(stderr, "Erro ao esperar pelo cozinheiro: %s\n",
                    strerror(erro));
            exit(1);
        }
    }

    /* 12. Mostrar o total de pratos. */
    printf("Total de pratos servidos: %d\n", total);

    /* 13. Enviar o fim de servico ao painel. */
    fim.mtype = 1;
    fim.fim = 1;

    if (msgsnd(msg_id, &fim,
               sizeof(fim) - sizeof(fim.mtype), 0) == -1) {

        perror("Erro ao enviar o fim de servico");
        exit(1);
    }

    /* 14. Destruir os semaforos e o mutex da fila. */
    destroy_semaphore(livres);
    destroy_semaphore(ocupados);
    destroy_semaphore(fogoes);
    destroy_mutex(mutex);

    /* 15. Libertar memoria e fechar o ficheiro. */
    free(threads_cozinheiros);
    free(ids);
    free(fila);

    fclose(ficheiro);

    printf("Cozinha terminou.\n");

    return 0;
}