// server_multi_reply.c
// Multi-client server that replies to the last client who sent a message.
// Compile: gcc server_multi_reply.c -o server_multi_reply -lpthread

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>

#define PORT 2000
#define BUF_SIZE 1024
#define MAX_CLIENTS 100

typedef struct {
    int sock;
    struct sockaddr_in addr;
} client_t;

client_t *clients[MAX_CLIENTS];
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

// pointer to the last client who sent a message
client_t *last_client = NULL;
pthread_mutex_t last_client_mutex = PTHREAD_MUTEX_INITIALIZER;

void remove_client(client_t *c) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i] == c) {
            clients[i] = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);

    // if removed client was last_client, clear it
    pthread_mutex_lock(&last_client_mutex);
    if (last_client == c) last_client = NULL;
    pthread_mutex_unlock(&last_client_mutex);
}

void *handle_client(void *arg) {
    client_t *cli = (client_t *)arg;
    char buf[BUF_SIZE];
    char addr_str[INET_ADDRSTRLEN];

    inet_ntop(AF_INET, &cli->addr.sin_addr, addr_str, sizeof(addr_str));
    printf("Client connected: %s:%d (sock=%d)\n", addr_str, ntohs(cli->addr.sin_port), cli->sock);

    while (1) {
        memset(buf, 0, sizeof(buf));
        ssize_t r = recv(cli->sock, buf, sizeof(buf) - 1, 0);
        if (r <= 0) {
            if (r == 0)
                printf("Client disconnected: %s:%d (sock=%d)\n", addr_str, ntohs(cli->addr.sin_port), cli->sock);
            else
                perror("recv");
            break;
        }

        buf[r] = '\0';

        // ✅ Corrected: pass buf to printf so it doesn't print format literals
        printf("[from %s:%d] %s\n", addr_str, ntohs(cli->addr.sin_port), buf);
        fflush(stdout);

        // Update last_client
        pthread_mutex_lock(&last_client_mutex);
        last_client = cli;
        pthread_mutex_unlock(&last_client_mutex);

        if (strcmp(buf, "exit") == 0) {
            printf("Closing connection with %s:%d\n", addr_str, ntohs(cli->addr.sin_port));
            break;
        }
    }

    close(cli->sock);
    remove_client(cli);
    free(cli);
    return NULL;
}

// Thread that reads server console input and sends it to last_client (if any)
void *server_input_thread(void *arg) {
    char line[BUF_SIZE];
    while (1) {
        printf("You (server)-> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            perror("fgets");
            break;
        }
        line[strcspn(line, "\n")] = '\0'; // remove newline

        if (strcmp(line, "quit_server") == 0) {
            printf("Server shutdown requested.\n");
            exit(0);
        }

        // Get last_client safely
        pthread_mutex_lock(&last_client_mutex);
        client_t *target = last_client;
        pthread_mutex_unlock(&last_client_mutex);

        if (!target) {
            printf("[server] No client has sent a message yet — nothing to reply to.\n");
            continue;
        }

        // send reply to the last client
        ssize_t s = send(target->sock, line, strlen(line), 0);
        if (s == -1) {
            perror("send to last_client");
        } else {
            char addr_str[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &target->addr.sin_addr, addr_str, sizeof(addr_str));
            printf("[server] Sent to %s:%d\n", addr_str, ntohs(target->addr.sin_port));
        }
    }
    return NULL;
}

int main() {
    int server_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1) {
        perror("bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 10) == -1) {
        perror("listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d\n", PORT);

    // start server input thread
    pthread_t input_tid;
    if (pthread_create(&input_tid, NULL, server_input_thread, NULL) != 0) {
        perror("pthread_create input thread");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // accept loop
    while (1) {
        int client_sock = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_sock == -1) {
            perror("accept");
            continue;
        }

        client_t *cli = malloc(sizeof(client_t));
        if (!cli) {
            perror("malloc");
            close(client_sock);
            continue;
        }
        cli->sock = client_sock;
        cli->addr = client_addr;

        pthread_mutex_lock(&clients_mutex);
        int added = 0;
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            if (clients[i] == NULL) {
                clients[i] = cli;
                added = 1;
                break;
            }
        }
        pthread_mutex_unlock(&clients_mutex);

        if (!added) {
            fprintf(stderr, "Max clients reached, rejecting connection\n");
            close(client_sock);
            free(cli);
            continue;
        }

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, (void *)cli) != 0) {
            perror("pthread_create");
            remove_client(cli);
            close(client_sock);
            free(cli);
            continue;
        }

        pthread_detach(tid);
    }

    close(server_fd);
    return 0;
}
