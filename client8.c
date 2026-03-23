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

typedef struct {
    int clientSocket;
    int flag;
    struct sockaddr_in serverAddr;
} ClientContext;



void* thread_send(void* arg) {
    ClientContext *threadData = (ClientContext*)arg;
    char sendbuf[256];
    int reqNumber = 1;
    while(!threadData->flag) {
        snprintf(sendbuf, sizeof(sendbuf), "%d", reqNumber);
        int sentcount = sendto(threadData->clientSocket, sendbuf, strlen(sendbuf), 0, (struct sockaddr*)&threadData->serverAddr, sizeof(threadData->serverAddr));
        if (sentcount > 0) {
            printf("Отправляем: %d\n", reqNumber);
            reqNumber++;
        }
        for (int i = 0; i < 10 && !threadData->flag; i++) {
            sleep(1); 
            // даже если убрать, по крайней мере в моей сети сервер справляется с огромным количеством запросов
            // я запустил три клиента и сервер справлялся
        }
    }
    return NULL;
}

void* thread_recv(void* arg) {
    ClientContext* threadData = (ClientContext*)arg;
    char rcvbuffer[256];

    while (!threadData->flag) {
        int recCount = recvfrom(threadData->clientSocket, rcvbuffer, sizeof(rcvbuffer)-1,0, NULL, NULL);
        if (recCount > 0) {
            rcvbuffer[recCount] = '\0';
            printf("Принято: %s\n", rcvbuffer);
        }
        else if (recCount == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                sleep(1);
            }
            else {
                perror("Ошибка recvfrom");
                sleep(1);
            }
        }
    }
    return NULL;
}


int main() {
    ClientContext data;
    data.flag = 0;

    pthread_t tID_send, tID_recv;
    struct sockaddr_in clientAddr;


    data.clientSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (data.clientSocket < 0) {
        perror("Ошибка создания сокета");
        exit(-1);
    }
    int flags = fcntl(data.clientSocket, F_GETFL, 0);
    fcntl(data.clientSocket, F_SETFL, flags | O_NONBLOCK);
    memset(&clientAddr, 0, sizeof(clientAddr));
    clientAddr.sin_family = AF_INET;
    clientAddr.sin_addr.s_addr = INADDR_ANY;
    clientAddr.sin_port = htons(0);
    if (bind(data.clientSocket, (struct sockaddr*)&clientAddr, sizeof(clientAddr)) < 0) {
        perror("Ошибка bind у клиента");
        close(data.clientSocket);
        exit(-2);
    }
    socklen_t len = sizeof(clientAddr);
    if (getsockname(data.clientSocket, (struct sockaddr*)&clientAddr, &len) == 0) {
        printf("Клиент привязан к IP: %s, port = %d\n", inet_ntoa(clientAddr.sin_addr), ntohs(clientAddr.sin_port));
        }
    memset(&data.serverAddr, 0, sizeof(data.serverAddr));
    data.serverAddr.sin_family = AF_INET;
    data.serverAddr.sin_port = htons(8080);
    data.serverAddr.sin_addr.s_addr = inet_addr("127.0.0.1");
    printf("Клиент запущен\n");
    pthread_create(&tID_send, NULL, thread_recv, &data);
    pthread_create(&tID_recv, NULL, thread_send, &data);
    getchar();
    printf("КЛИЕНТ: закругляемся\n");
    data.flag = 1;
    pthread_join(tID_send, NULL);
    pthread_join(tID_recv, NULL);
    shutdown(data.clientSocket, 2);
    close(data.clientSocket);
    printf("КЛИЕНТ: успешно завершил\n");
    return 0;
}