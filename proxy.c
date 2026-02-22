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
#include <fcntl.h>

#define MAXGETLEN 2048 
#define MAXLINKLEN 2048
#define MAXLINE 512
#define MAXDOMAINLEN 256
#define MAXCACHE 2
#define PORT 80

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

typedef struct Proxy {
    int clientfd;
    int hostfd;

    int port;
    char* ip;    

    char url[MAXLINKLEN]; // current page URL
    char domain[MAXDOMAINLEN]; // current domain
    char path[MAXLINKLEN]; // current path
    
    char req_buffer[MAXGETLEN]; // holds latest data recieved from client 
    char** cache;
    int cache_index;

    struct sockaddr_in server_addr;
    struct sockaddr_in client_addr;
} Proxy;

void open_client_socket(Proxy* proxy);
void recieve_requests(Proxy* proxy);
int parse_get_req(Proxy* proxy);
void open_host_socket(Proxy* proxy);
void connect_to_host(Proxy* proxy);
void request_to_host(Proxy* proxy);
void recieve_from_host(Proxy* proxy, int cfd);
void cache_update(char* cache_file, Proxy* proxy);
void empty_cache();

int main() {
    empty_cache();
    srand(time(NULL));
    
    Proxy* proxy = calloc(1, sizeof(Proxy));
    proxy->port = (rand() % 3000) + 3000;   
    proxy->ip = "127.0.0.1";
    
    open_client_socket(proxy);
    recieve_requests(proxy);

    close(proxy->clientfd);
}

void open_client_socket(Proxy* proxy){ 
    proxy->clientfd = socket(AF_INET, SOCK_STREAM, 0); 
    if (proxy->clientfd == -1) { 
        printf("Proxy socket creation failed: %s\n", strerror(errno)); 
        exit(0); 
    } else {
        printf("Proxy socket successfully created\n"); 
    }

    proxy->server_addr.sin_family = AF_INET; 
    proxy->server_addr.sin_addr.s_addr = inet_addr(proxy->ip);
    proxy->server_addr.sin_port = htons(proxy->port);
    
    if (bind(proxy->clientfd, (struct sockaddr*) &(proxy->server_addr), sizeof(proxy->server_addr)) < 0) {
        perror("Socket bind failed\n");
        exit(1);
    }    
}

void recieve_requests(Proxy* proxy) {
    printf("Proxy waiting on IP: 127.0.0.1, Port: %d\n", proxy->port);
    
    if (listen(proxy->clientfd, 1) < 0) {
        perror("Listen failed");
        exit(1);
    }

    char buffer[MAXGETLEN];
    int n;
    int len = sizeof(proxy->client_addr);
    while (1) {
        int cfd = accept(proxy->clientfd, (struct sockaddr*) &(proxy->client_addr), (socklen_t*) &len);
        if (cfd < 0) {
            printf("Accept failed\n");
            exit(1);        
        }

        printf("Client connected\n");

        memset(proxy->req_buffer, 0, sizeof(buffer));        
        n = recv(cfd, proxy->req_buffer, MAXGETLEN, 0);
        proxy->req_buffer[n] = '\0';
        
        if (n > 0) {
            printf("Recieved:\n%s", proxy->req_buffer);    
        }

        parse_get_req(proxy);

        //if (cache_hit()) {
        //    send_cached(proxy);
        //} else {
            open_host_socket(proxy);
            connect_to_host(proxy);
            request_to_host(proxy);
            recieve_from_host(proxy, cfd);
        //}

        close(cfd);
    } 
}

/*
 * Seperates the domain and path sections of the URL in the GET request.
 * 
 * @return 0 if success, 1 otherwise
 */
int parse_get_req(Proxy* proxy){
    memset(proxy->domain, 0, sizeof(proxy->domain));
    memset(proxy->path, 0, sizeof(proxy->path));

    char* domain_start;

    if (strstr(proxy->req_buffer, "://") != NULL) {
        domain_start = strstr(proxy->req_buffer, "://") + 3;
    } else {
        printf("Could not parse domain\n");
        return 1;
    }

    char* path_start = strchr(domain_start, '/');

    if (path_start != NULL) {
        int domain_len = path_start - domain_start;
        int max = (domain_len < sizeof(proxy->domain) - 1) ? domain_len : sizeof(proxy->domain) - 1; 
        strncpy(proxy->domain, domain_start, max);
        strncpy(proxy->path, path_start, sizeof(proxy->path) - 1);
    } else {
        strncpy(proxy->domain, domain_start, sizeof(proxy->domain) - 1);
        strcpy(proxy->path, "/");
    }

    return 0;
}

/*
 * Attempts to create a socket for communication with host.
 */
void open_host_socket(Proxy* proxy) {
    proxy->hostfd = socket(AF_INET, SOCK_STREAM, 0); 
    
    if (proxy->hostfd == -1) { 
        printf("Socket creation failed: %s\n", strerror(errno)); 
        exit(0); 
    } else {
        printf("Socket successfully created\n"); 
    }
}

/* 
 * Attempts to connect to the host server.
 */
void connect_to_host(Proxy* proxy) {
    struct sockaddr_in servaddr; 
    bzero(&(servaddr), sizeof(servaddr)); 
    servaddr.sin_family = AF_INET; 

    struct hostent* server = gethostbyname(proxy->domain);
    if (server == NULL) {
        printf("No such host %s\n", proxy->domain);
        close(proxy->hostfd);
        exit(1);
    }
    struct in_addr** addr_list = (struct in_addr**) server->h_addr_list;
    servaddr.sin_addr = *addr_list[0];
    servaddr.sin_port = htons(PORT); 

    if (connect(proxy->hostfd, (struct sockaddr*)&(servaddr), sizeof(servaddr)) != 0) { 
        printf("Connection with server failed: %s\n", strerror(errno)); 
        exit(0); 
    } else {
        printf("Connected to server\n"); 
    }
}

/*
 * Sends GET request to host server.
 */
void request_to_host(Proxy* proxy){
    char request[4096];
    
    snprintf(request, sizeof(request),
            "GET %s HTTP/1.1\r\n"
            "Host: %s \r\n"
            "User-Agent: MyOwnBrowser 1.0\r\n"
            "Connection: close\r\n"
            "\r\n", 
            proxy->path, proxy->domain);

    if (write(proxy->hostfd, request, strlen(request)) < 0) {
        printf("Cannot send: %s\n", strerror(errno));
        close(proxy->hostfd);
        exit(0);
    }
}

/*
 * Recives HTTP response from host and writes it to file.
 */
void recieve_from_host(Proxy* proxy, int cfd) { 
    char safe_path[MAXLINKLEN];
    strncpy(safe_path, proxy->path, MAXLINKLEN);
    for (int i = 0; safe_path[i]; i++) {
        if (safe_path[i] == ' ' || safe_path[i] == '\r' || safe_path[i] == '\n') {
            safe_path[i] = '\0';
            break; 
        } else if (safe_path[i] == '/') {
            safe_path[i] = '_';
        }
    }
    
    int max_len = MAXDOMAINLEN + MAXLINKLEN + strlen(".cache/_") + 1;
    char cache_file[max_len];
    snprintf(cache_file, max_len, "./cache/%s%s", proxy->domain, safe_path);
        
    int fd = open(cache_file, O_WRONLY | O_APPEND | O_CREAT, 0700);
    if (fd < 0){
        printf("Could not create cache file\nEnsure /cache directory exists\n");
        close(fd);
        return;
    }

    int n;
    char buffer[MAXLINE];
    while ((n = read(proxy->hostfd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';
        write(fd, buffer, n);

        if (send(cfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n");
            break;
        }
    }

    close(fd);
    cache_update(cache_file, proxy);

    if (n < 0) {
        printf("Failed to read from socket: %s\n", strerror(errno));
    }
}

/*
 * Adds a new file to the cache. Uses FIFO replacement.
 *
 * @param cache_file the name of the file to add
 */
void cache_update(char* cache_file, Proxy* proxy) {
    int* index = &(proxy->cache_index);

    if (proxy->cache == NULL){
        proxy->cache = calloc(MAXCACHE, sizeof(char*));
        *index = 0;
        for (int i = 0; i < MAXCACHE; i++) {
            proxy->cache[i] = NULL;
        }
    } 
    
    if (proxy->cache[*index] != NULL) {
        remove(proxy->cache[*index]); // delete file at next cache position (oldest)
        free(proxy->cache[*index]);
    }

    proxy->cache[*index] = malloc(MAXLINKLEN * sizeof(char));
    MEMCHECK(proxy->cache[*index]);

    memset(proxy->cache[*index], '\0', MAXLINKLEN);
    memcpy(proxy->cache[*index], cache_file, strlen(cache_file));
    
    *index = (*index + 1) % MAXCACHE;
}

void empty_cache() { 
    system("rm -rf ./cache/*");
}
