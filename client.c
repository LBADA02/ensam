// client.c
// Compile: gcc client.c -o client -lpthread
// Usage: ./client <server-ip>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>

#define PORT 2000
#define BUF_SIZE 1024

int sockfd;

void *recv_thread(void *arg) {
    char buf[BUF_SIZE];
    while (1) {
        memset(buf, 0, sizeof(buf));
        ssize_t r = recv(sockfd, buf, sizeof(buf) - 1, 0);
        if (r <= 0) {
            if (r == 0)
                printf("\n[info] Server closed connection.\n");
            else
                perror("\nrecv");
            exit(0);
        }
        buf[r] = '\0';
        printf("\nServer: %s\nYou: ", buf);
        fflush(stdout);
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <server-ip>\n", argv[0]);
        return 1;
    }
    const char *server_ip = argv[1];

    struct sockaddr_in serv_addr;
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);
    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        fprintf(stderr, "Invalid address: %s\n", server_ip);
        close(sockfd);
        return 1;
    }

    if (connect(sockfd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) == -1) {
        perror("connect");
        close(sockfd);
        return 1;
    }

    printf("Connected to %s:%d\n", server_ip, PORT);

    pthread_t tid;
    if (pthread_create(&tid, NULL, recv_thread, NULL) != 0) {
        perror("pthread_create");
        close(sockfd);
        return 1;
    }

    // main thread: read from stdin and send to server
    char line[BUF_SIZE];
    while (1) {
        printf("You: ");
        if (!fgets(line, sizeof(line), stdin)) break;
        line[strcspn(line, "\n")] = '\0';
        if (send(sockfd, line, strlen(line), 0) == -1) {
            perror("send");
            break;
        }
        if (strcmp(line, "exit") == 0) {
            printf("Exiting client.\n");
            break;
        }
    }

    close(sockfd);
    return 0;
}
