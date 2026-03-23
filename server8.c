#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sys/queue.h>
#include <errno.h>


struct requestEntry{
    int reqNumber;
    struct sockaddr_in client_addr;
    socklen_t addrLen;
    STAILQ_ENTRY(requestEntry) entries;
};



typedef struct {
    int serverSocket;
    int flag;
    pthread_mutex_t queueMutex;
    STAILQ_HEAD(stailhead, requestEntry) reqQueue;
} ServerContext;



void* thread_recv(void* arg) { // принимаем запрос и кладем его в очередь
    ServerContext* threadData = (ServerContext*)arg;
    char buffer[256];
    struct sockaddr_in client_addr;
    /*
    sockaddar_in - структура, в ней sin_port обычно принимает значение из определенного пула спецаильных портов, мы ставим в main sin_port = 8080, этот порт что-то
    типа стандарта, чтобы не попасть на занятые порты FTP, SMTP и др. вообще 80 - http порт, можно ввести, например vec.etu.ru:80 и мы попадем на сайт, просто 80 порт обычно занят
    и вроде как требует root правы
    */
    socklen_t addr_len = sizeof(client_addr);

    while (!threadData->flag) {
        int mesCount = recvfrom(threadData->serverSocket, buffer, sizeof(buffer)-1, 0, (struct sockaddr*)&client_addr, &addr_len);
        if (mesCount > 0) {
            buffer[mesCount] = '\0';
            int req_num = atoi(buffer);
            printf("СЕРВЕР: получено сообщение: %#d. Client ip = %s, port = %d\n", req_num, inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
            /*
            ntoa - конвертирует нашу "127.0.0.1" в двоичный код
            ntohs, htons - конверторы из little endian в big endian и наоборот (порядок записи байтов)
            */
            struct requestEntry *newReq = malloc(sizeof(struct requestEntry));
            newReq->reqNumber = req_num;
            newReq -> client_addr = client_addr;
            newReq -> addrLen = addr_len;

            pthread_mutex_lock(&threadData->queueMutex);
            STAILQ_INSERT_TAIL(&threadData->reqQueue, newReq, entries);
            pthread_mutex_unlock(&threadData->queueMutex);
        }
        else if (mesCount == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                sleep(1);
            } 
            else {
                perror("Ошибка recieve");
                sleep(1);
            }
        }
    }
    return NULL;
}



void* threadProcess(void* arg) { // обрабатываем и отпраляем pagesize
    ServerContext *threadData = (ServerContext*)arg;
    char sendbuf[256];
    while (!threadData->flag) {
        pthread_mutex_lock(&threadData->queueMutex);
        if (!STAILQ_EMPTY(&threadData->reqQueue)) {
            struct requestEntry *req = STAILQ_FIRST(&threadData->reqQueue);
            STAILQ_REMOVE_HEAD(&threadData->reqQueue, entries);
            pthread_mutex_unlock(&threadData->queueMutex);
            int pagesize = getpagesize();
            snprintf(sendbuf, sizeof(sendbuf), "Запрос: %d, pagesize: %d bytes\n", req->reqNumber, pagesize); // записываем данные в буффер sendbuf, а не в stdout, причем snprint - безопасная
            int sentcount = sendto(threadData->serverSocket, sendbuf, strlen(sendbuf), 0, (struct sockaddr*)&(req->client_addr), req->addrLen);
            if (sentcount == -1) {
                perror("Ошибка sendto");
                //exit(-1);
            }
            else {
                printf("Отправка: ответ на запрос %#d отправлен\n", req->reqNumber);
            }
            free(req);
        }
        else {
            pthread_mutex_unlock(&threadData->queueMutex);
            sleep(1);
        }
    }
    return NULL;
}



int main() {
    ServerContext servdata;
    servdata.flag = 0;
    pthread_mutex_init(&servdata.queueMutex, NULL);
    STAILQ_INIT(&servdata.reqQueue);

    pthread_t tID_recv, tID_prcoess;
    struct sockaddr_in server_addr;

    servdata.serverSocket = socket(AF_INET, SOCK_DGRAM, 0); // AF_INET - семейство адресов IPv4, SOCK_DGRAM - UDP
    if (servdata.serverSocket < 0) {
        perror("Ошибка создания сокета");
        exit(-1);
    }
    printf("Сокет успешно создан..\n");
    int optval = 1;
    setsockopt(servdata.serverSocket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    // SO_REUSEADDR - позволяет другому процессу забиндиться на этот же адрес, sol_socket - позволяет нам настроить сокет
    int flags = fcntl(servdata.serverSocket, F_GETFL, 0);
    fcntl(servdata.serverSocket, F_SETFL, flags | O_NONBLOCK);

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    // inaddr_any позволяет забиндить сокет на все доступные сетевые интерфейс, принимать запросы от разных адресов, вообще
    // наверное избыточно, потому что в рамках этой работы достаточно INADDR_LOOPBACK, чтобы слушать просто с 127.0.0.1
    server_addr.sin_port = htons(8080);
    if (bind(servdata.serverSocket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Ошибка bind");
        close(servdata.serverSocket);
        exit(-2);
    }
    printf("BIND корректно отработал\n");
    printf("UDP сервер запущен...\n");
    pthread_create(&tID_recv, NULL, thread_recv, &servdata);
    pthread_create(&tID_prcoess, NULL, threadProcess, &servdata);
    getchar();
    servdata.flag = 1;
    pthread_join(tID_recv, NULL);
    pthread_join(tID_prcoess, NULL);
    struct requestEntry *req;
    while (!STAILQ_EMPTY(&servdata.reqQueue)) {
        req = STAILQ_FIRST(&servdata.reqQueue);
        STAILQ_REMOVE_HEAD(&servdata.reqQueue, entries);
        free(req);
    }
    shutdown(servdata.serverSocket, 2);
    close(servdata.serverSocket);
    pthread_mutex_destroy(&servdata.queueMutex);
    printf("Конец!\n");


    return 0;
}