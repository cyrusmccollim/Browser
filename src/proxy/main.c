/* proxy.c
 * Cyrus McCollim
 * A simple proxy server with cache.
 * Input: N/A
 * Output: Port & IP, Server messages
 */

#include "proxy.h"

#include <time.h>
#include <pthread.h>

sem_t client_sem;

/*
 * Entry to the program. Outputs Port/IP. Wipes the cache and starts the loop.
 */
int main() {
    signal(SIGPIPE, SIG_IGN); // prevents crash on a socket error
    delete_cache();
    srand(time(NULL));

    Proxy* proxy = calloc(1, sizeof(Proxy));
    proxy->port = (rand() % 3000) + 3000;

    char hostname[256];
    struct hostent* host_entry;
    gethostname(hostname, sizeof(hostname));
    host_entry = gethostbyname(hostname);
    proxy->ip = inet_ntoa(*((struct in_addr*) host_entry->h_addr_list[0]));

    sem_init(&client_sem, 0, MAX_CLIENTS);

    open_listen_socket(proxy);
    recieve_requests(proxy);

    sem_destroy(&client_sem);
    close(proxy->listenfd);
}

/*
 * Sets up the proxy's own port.
 *
 * @param proxy the main struct
 * @return SUCCESS if the socket opened and bound, FAIL otherwise
 */
int open_listen_socket(Proxy* proxy){
    proxy->listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (proxy->listenfd == -1) {
        printf("Proxy socket creation failed: %s\n", strerror(errno));
        return FAIL;
    } else {
        printf("Proxy socket successfully created\n");
    }

    struct sockaddr_in host_addr;
    host_addr.sin_family = AF_INET;
    host_addr.sin_addr.s_addr = INADDR_ANY;
    host_addr.sin_port = htons(proxy->port);

    if (bind(proxy->listenfd, (struct sockaddr*) &host_addr, sizeof(host_addr)) < 0) {
        perror("Socket bind failed\n");
        return FAIL;
    }

    return SUCCESS;
}

/*
 * Waits for connections and spawns a thread per client connection.
 *
 * @param proxy the main struct
 */
void recieve_requests(Proxy* proxy) {
    printf("Proxy IP: %s, Port: %d\nWaiting\n", proxy->ip, proxy->port);

    if (listen(proxy->listenfd, 1) < 0) {
        perror("Listen failed\n");
        return;
    }

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int clientfd = accept(proxy->listenfd, (struct sockaddr*) &client_addr, &client_len);
        if (clientfd < 0) {
            printf("Client connection failed\n");
            return;
        }

        sem_wait(&client_sem);

        pthread_t t;
        ThreadArgs* args = malloc(sizeof(ThreadArgs));
        args->clientfd = clientfd;
        args->clientip = inet_ntoa(client_addr.sin_addr);
        args->clientport = ntohs(client_addr.sin_port);
        args->proxy = proxy;
        pthread_create(&t, NULL, (void*) thread, args);
        pthread_detach(t);

        printf("\nNew client thread: IP %s Port %d\n", args->clientip, args->clientport);
    }
}

/*
 * Handles one client connection.
 *
 * @param args ThreadArgs containing clientfd and proxy pointer
 */
void thread(void* args) {
    ThreadArgs* T = (ThreadArgs*) args;
    int clientfd = T->clientfd;
    char* ip = T->clientip;
    int port = T->clientport;
    Proxy* proxy = T->proxy;

    struct timeval tv;
    tv.tv_sec = CLIENT_TIMEOUT;
    tv.tv_usec = 0;
    setsockopt(clientfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    while (1) {
        int hostfd;
        char buffer[MAXGETLEN];
        char domain[MAXDOMAINLEN];
        char path[MAXLINKLEN];
        char resource_name[MAXFILENAME];

        memset(buffer, 0, sizeof(buffer));
        int n = recv(clientfd, buffer, MAXGETLEN - 1, 0);

        printf("\nIP: %s Port: %d\n", ip, port);

        if (n <= 0) {
            if (n == 0) {
                printf("Client disconnected\n");
            } else {
                printf("Client timeout or recv error\n");
            }
            break;
        }
        buffer[n] = '\0';

        if (validate_req(buffer, clientfd) == FAIL) {
            send_status(400, clientfd);
            continue;
        }

        char* keep_alive_ptr = strstr(buffer, "Connection: keep-alive");
        if (keep_alive_ptr != NULL) {
            memcpy(keep_alive_ptr, "Connection: close     ", strlen("Connection: close     "));
        }

        if (parse_url(proxy, buffer, domain, path, resource_name) == FAIL) {
            send_status(400, clientfd);
            continue;
        }

        printf("Requested URL: %s%s\n", domain, path);

        printf("Sending data\n");
        if (use_cache(proxy, resource_name, clientfd) == SUCCESS) {
            printf("Cache hit on %s\n", resource_name);
        } else {
            printf("Cache miss of %s\n", resource_name);

            if (get_host_socket(&hostfd) == FAIL) {
                send_status(504, clientfd);
                continue;
            }

            if (contact_host(proxy, resource_name, domain, path, hostfd, clientfd, buffer) == FAIL) {
                send_status(504, clientfd);
                continue;
            }
        }

        printf("Data sent\n");
    }

    printf("Closed client thread: IP %s Port %d\n", ip, port);
    free(T);
    close(clientfd);
    sem_post(&client_sem);
}
