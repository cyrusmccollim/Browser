/* proxy.c
 * Cyrus McCollim
 * A simple proxy server with cache.
 * Input: N/A
 * Output: Port & IP, Server messages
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
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>

#define MAXLINE 512
#define MAXGETLEN 4096 
#define MAXLINKLEN 2048
#define MAXDOMAINLEN 256
#define MAXFILENAME 4096
#define PORT 80

#define MAX_CLIENTS 10
#define CLIENT_TIMEOUT 20
#define HOST_TIMEOUT 10

#define FAIL 1
#define SUCCESS 0

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

typedef struct Proxy {
    int port;
    char* ip;
    char** cache; // list of file names in cache
    int cache_index; // next index for cache add
	int listenfd;
    int MAXCACHE;
} Proxy;

typedef struct ThreadArgs {
    int clientfd;
    char* clientip;
    int clientport;
    Proxy* proxy;
} ThreadArgs;

sem_t client_sem;

void recieve_requests(Proxy* proxy);
int validate_req(char* req, int clientfd);
void send_status(int code, int clientfd);

int open_listen_socket(Proxy* proxy);
int parse_url(Proxy* proxy, char* get_req, char* domain, char* path, char* resource_name);
int parse_status_code(char* response);

int get_host_socket(int* hostfd);
int connect_to_host(Proxy* proxy, int hostfd, char* domain);
int request_from_host(Proxy* proxy, int hostfd, char* buffer);
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int hostfd, int clientfd, char* buffer);
int get_from_host(Proxy* proxy, char* resource_name, int hostfd, int clientfd);

int use_cache(Proxy* proxy, char* resource_name, int clientfd);
void cache_update(Proxy* proxy, char* resource_name);
void delete_cache();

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
 * Sends back an error message.
 *
 * @param code the status code like 400 or 504
 * @param clientfd where to send the error
 */
void send_status(int code, int clientfd) {
    char response[MAXLINE];
    char* body;
    char* status;

    switch (code) {
        case 400:
            status = "HTTP/1.1 400 Bad Request";
            body = "Request is not HTTP/1.1 GET";
            break;
        case 504:
            status = "HTTP/1.1 504 Bad Gateway";
            body = "Failed to communicate with host";
            break;
        default:
            status = "HTTP/1.1 500 Server Error";
            body = "An unknown error occurred";
            break;
    }

    snprintf(response, sizeof(response),
             "%s\r\n"
             "Content-Length: %ld\r\n"
             "Connection: keep-alive\r\n"
             "\r\n"
             "%s",
             status, strlen(body), body);

    send(clientfd, response, strlen(response), 0);
    printf("Sent %d error to client\n", code);
}

/* 
 * Makes sure the browser is actually sending a GET request and using HTTP 1.1.
 *
 * @param buffer the raw request from the browser
 * @param clientfd the socket for the browser
 * @return SUCCESS if it is valid, FAIL if not
 */
int validate_req(char* buffer, int clientfd) {
	char method[16];
    char url[MAXLINKLEN];
    char version[16];
	sscanf(buffer, "%s %s %s", method, url, version);

	if (strcmp(method, "GET") != 0 || strcmp(version, "HTTP/1.1") != 0) {
        return FAIL;
	}
	
	return SUCCESS;	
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
 * Breaks the URL into the host and path and makes filename for the cache.
 *
 * @param proxy the main struct
 * @param get_req the raw request string
 * @param domain where to store the host name
 * @param path where to store the url path
 * @param resource_name the final filename for the cache
 * @return SUCCESS if parsed okay, FAIL if missing info
 */
int parse_url(Proxy* proxy, char* get_req, char* domain, char* path, char* resource_name){
    memset(domain, 0, MAXDOMAINLEN);
    memset(path, 0, MAXLINKLEN);

    char* domain_start = strstr(get_req, "://");
    if (domain_start == NULL) { return FAIL; }
    domain_start += 3;

    char* url_end = strchr(domain_start, ' ');
    if (url_end == NULL) { return FAIL; }

    char* path_start = strchr(domain_start, '/');

    if (path_start != NULL && path_start < url_end) {
        strncpy(domain, domain_start, path_start - domain_start);
        strncpy(path, path_start, url_end - path_start);
    } else {
        strncpy(domain, domain_start, url_end - domain_start);
        strcpy(path, "/");
    } 
    
	snprintf(resource_name, MAXFILENAME, "./cache/%s%s", domain, path);

	for (int i = strlen("./cache/"); resource_name[i] != '\0'; i++) {
        if (resource_name[i] == '/') {
            resource_name[i] = '_';
        }
    }
	     
    return SUCCESS;
}

/*
 * Parses the HTTP status code from the first line of a response.
 *
 * @param response the beginning of the HTTP response
 * @return the status code (e.g. 200, 404), or 0 on failure
 */
int parse_status_code(char* response) {
    int code = 0;
    if (sscanf(response, "HTTP/%*d.%*d %d", &code) == 1) {
        return code;
    }
    return 0;
}

/* 
 * Opens up a socket for communication with host.
 *
 * @param hostfd pointer to store the new file descriptor
 * @return SUCCESS if the socket is ready, FAIL if not
 */
int get_host_socket(int* hostfd) {
    int fd = socket(AF_INET, SOCK_STREAM, 0); 

    struct timeval tv;
    tv.tv_sec = HOST_TIMEOUT; 
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));

    if (fd < 0) { 
        printf("Socket creation failed: %s\n", strerror(errno)); 
        return FAIL; 
    } else {
        *hostfd = fd;
        printf("Socket successfully created\n"); 
    }

	return SUCCESS;
}

/* 
 * Attempts to connect to the host server.
 *
 * @param proxy the main struct
 * @param hostfd the socket to the host
 * @param domain the website address to connect to
 * @return SUCCESS if it connected, FAIL if the host is down or not found
 */
int connect_to_host(Proxy* proxy, int hostfd, char* domain) {
    struct sockaddr_in servaddr; 
    bzero(&servaddr, sizeof(servaddr)); 
    servaddr.sin_family = AF_INET; 

    struct hostent* server = gethostbyname(domain);
    if (server == NULL) {
        printf("No such host %s\n", domain);
        close(hostfd);
        return FAIL;
    }
    struct in_addr** addr_list = (struct in_addr**) server->h_addr_list;
    servaddr.sin_addr = *addr_list[0];
    servaddr.sin_port = htons(PORT); 

    if (connect(hostfd, (struct sockaddr*) &servaddr, sizeof(servaddr)) != 0) { 
        printf("Connection with host server failed: %s\n", strerror(errno)); 
        return FAIL; 
    } else {
        printf("Connected to host server\n"); 
   }

	return SUCCESS;
}

/* 
 * Sends GET request to the host website.
 *
 * @param proxy the main struct
 * @param hostfd the socket to the host
 * @param buffer the raw GET request to forward
 * @return SUCCESS if sent, FAIL if could not write to socket
 */
int request_from_host(Proxy* proxy, int hostfd, char* buffer){
    if (write(hostfd, buffer, strlen(buffer)) < 0) {
        printf("Cannot send: %s\n", strerror(errno));
        close(hostfd);
        return FAIL;
    }

	return SUCCESS;
}

/* 
 * Grabs the data from the host, saves to a file only if 200, and sends to client.
 *
 * @param proxy the main struct
 * @param resource_name the filename to save the data in
 * @param hostfd the host's socket
 * @param clientfd the browser's socket
 * @return SUCCESS if no problems, FAIL otherwise
 */
int get_from_host(Proxy* proxy, char* resource_name, int hostfd, int clientfd) {  
    int n;
    int status_code = 0;
    int cache_fd = -1;
    char buffer[MAXLINE];

    /* Read first chunk to get the status code */
    n = read(hostfd, buffer, MAXLINE - 1);
    if (n <= 0) {
        printf("Failed to read from host: %s\n", strerror(errno));
        close(hostfd);
        return FAIL;
    }
    buffer[n] = '\0';

    status_code = parse_status_code(buffer);

    if (status_code == 200) {
        cache_fd = open(resource_name, O_WRONLY | O_APPEND | O_CREAT, 0700);
        if (cache_fd < 0) {
            printf("Could not create cache file\nEnsure /cache directory exists\n");
        }
    } else {
        printf("Non-200 response (%d), skipping cache\n", status_code);
    }

    /* Write and send the first chunk */
    if (cache_fd >= 0) {
        write(cache_fd, buffer, n);
    }
    if (send(clientfd, buffer, n, 0) < 0) {
        printf("Failed to send to client\n");
        close(hostfd);
        if (cache_fd >= 0) close(cache_fd);
        return FAIL;
    }

    /* Read remaining data */
    while ((n = read(hostfd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';

        if (cache_fd >= 0) {
            write(cache_fd, buffer, n);
        }

        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n");
    		close(hostfd);
            if (cache_fd >= 0) close(cache_fd);
            return FAIL;
        }
    }

    close(hostfd);
    if (cache_fd >= 0) close(cache_fd);

    if (n < 0) {
        printf("Failed to read from socket: %s\n", strerror(errno));
		return FAIL;
    }

    if (status_code == 200 && cache_fd >= 0) {
        cache_update(proxy, resource_name);
    }

	return SUCCESS;
}

/* 
 * Call all the host-related functions.
 *
 * @param proxy the main struct
 * @param resource_name the cache filename
 * @param domain the host name
 * @param path the page path
 * @param hostfd the host socket
 * @param clientfd the browser's socket
 * @param buffer the original GET request
 * @return SUCCESS if everything worked, FAIL if any part broke
 */
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int hostfd, int clientfd, char* buffer) {
	if (connect_to_host(proxy, hostfd, domain)) {
        return FAIL;
    }

    if (request_from_host(proxy, hostfd, buffer) || get_from_host(proxy, resource_name, hostfd, clientfd)) { 
        close(hostfd);
        return FAIL;		
	}

	return SUCCESS;
}

/* 
 * Tries to find the file in the cache folder and send it.
 *
 * @param proxy the main struct
 * @param resource_name the file to look for
 * @param clientfd the browser's socket
 * @return SUCCESS if hit, FAIL if miss
 */
int use_cache(Proxy* proxy, char* resource_name, int clientfd) {
    int fd = open(resource_name, O_RDONLY);
    if (fd < 0) {
        return FAIL;
	}

    int n;
    char buffer[MAXLINE];
    while ((n = read(fd, buffer, MAXLINE - 1)) > 0) {
        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n"); 
            close(fd);
            return FAIL;
        }
    }

    close(fd);
    return SUCCESS;
}

/* 
 * Adds a filename to the cache list and deletes the oldest file if full.
 *
 * @param proxy the main struct
 * @param resource_name the name of the file to add
 */
void cache_update(Proxy* proxy, char* resource_name) {
    int* index = &(proxy->cache_index);

	if (proxy->cache == NULL) {
        proxy->MAXCACHE = 1024;
        proxy->cache = calloc(proxy->MAXCACHE, sizeof(char*));
        MEMCHECK(proxy->cache);
        *index = 0;
    }

    if (*index >= proxy->MAXCACHE) {
        int old_size = proxy->MAXCACHE;
        proxy->MAXCACHE *= 1.5; 
        
		char** temp = realloc(proxy->cache, proxy->MAXCACHE * sizeof(char*));
        MEMCHECK(temp); 
        proxy->cache = temp;

        for (int i = old_size; i < proxy->MAXCACHE; i++) {
            proxy->cache[i] = NULL;
        }
    }

    if (proxy->cache[*index] != NULL) {
        remove(proxy->cache[*index]);
        free(proxy->cache[*index]);
    }

    proxy->cache[*index] = strdup(resource_name);
    MEMCHECK(proxy->cache[*index]);

    (*index)++;
}

/*
 * Deletes ./cache directory.
 */
void delete_cache() { 
    system("mkdir -p cache");
    system("rm -rf ./cache/*");
}
