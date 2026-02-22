/* proxy.c
 * Cyrus McCollim
 * A simple proxy server with cache.
 * Input: 
 * Output:
 */

#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netdb.h> 
#include <stdio.h> 
#include <stdlib.h> 
#include <string.h> 
#include <sys/socket.h> 
#include <time.h>

#define MAXGETLEN 2048 

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

typedef struct Proxy {
    int sockfd;
    int port;
    char* ip;
    struct sockaddr_in server_addr;
    struct sockaddr_in client_addr;

} Proxy;

void create_socket(Proxy* proxy);
void recieve_requests(Proxy* proxy);

int main() {
    srand(time(NULL));
    
    Proxy* proxy = calloc(1, sizeof(Proxy));
    proxy->port = (rand() % 3000) + 3000;   
    proxy->ip = "127.0.0.1";
    
    create_socket(proxy);
    recieve_requests(proxy);

    close(proxy->sockfd);
}

void create_socket(Proxy* proxy){ 
    proxy->sockfd = socket(AF_INET, SOCK_STREAM, 0); 
    if (proxy->sockfd == -1) { 
        printf("Proxy socket creation failed: %s\n", strerror(errno)); 
        exit(0); 
    } else {
        printf("Proxy socket successfully created\n"); 
    }

    proxy->server_addr.sin_family = AF_INET; 
    proxy->server_addr.sin_addr.s_addr = inet_addr(proxy->ip);
    proxy->server_addr.sin_port = htons(proxy->port);
    
    if (bind(proxy->sockfd, (struct sockaddr*) &(proxy->server_addr), sizeof(proxy->server_addr)) < 0) {
        perror("Socket bind failed\n");
        exit(1);
    }    
}

void recieve_requests(Proxy* proxy) {
    printf("Proxy waiting on IP: 127.0.0.1, Port: %d\n", proxy->port);
    
    if (listen(proxy->sockfd, 1) < 0) {
        perror("Listen failed");
        exit(1);
    }

    char buffer[MAXGETLEN];
    int n;
    int len = sizeof(proxy->client_addr);
    while (1) {
        int fd = accept(proxy->sockfd, (struct sockaddr*) &(proxy->client_addr), (socklen_t*) &len);
        if (fd < 0) {
            printf("Accept failed\n");
            exit(1);        
        }

        printf("Client connected\n");

        memset(buffer, 0, sizeof(buffer));        
        n = recv(fd, buffer, MAXGETLEN, 0);
        buffer[n] = '\0';
        
        if (n > 0) {
            printf("Handling:\n%s", buffer);    
        }

        close(fd);
    } 
}
