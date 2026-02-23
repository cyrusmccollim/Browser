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

#define MAXLINE 512
#define MAXGETLEN 4096 
#define MAXLINKLEN 2048
#define MAXDOMAINLEN 256
#define MAXFILENAME 4096
#define MAXCACHE 1024
#define PORT 80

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
    int hostfd;
} Proxy;

void recieve_requests(Proxy* proxy);
int open_listen_socket(Proxy* proxy);
int parse_url(Proxy* proxy, char* get_req, char* domain, char* path, char* resource_name);

int open_host_socket(Proxy* proxy);
int connect_to_host(Proxy* proxy, char* domain);
int request_from_host(Proxy* proxy, char* domain, char* path);
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int clientfd);
int get_from_host(Proxy* proxy, char* resource_name, int clientfd);

int use_cache(Proxy* proxy, char* resource_name, int clientfd);
void cache_update(Proxy* proxy, char* resource_name);
void delete_cache();

/* 
 * Entry to program.
 */
int main() {
    delete_cache();
    srand(time(NULL));
    
    Proxy* proxy = calloc(1, sizeof(Proxy));
    proxy->port = (rand() % 3000) + 3000;   
    proxy->ip = "127.0.0.1";
    
	open_listen_socket(proxy);
    recieve_requests(proxy);

    close(proxy->listenfd);
}

/*
 * The main loop for listening to requests and handling them.
 */
void recieve_requests(Proxy* proxy) {
   	printf("IP: %s, Port: %d\nProxy waiting\n", proxy->ip, proxy->port);
    
    if (listen(proxy->listenfd, 1) < 0) {
        perror("Listen failed\n");
        return;
    }

	char buffer[MAXGETLEN];
    char domain[MAXDOMAINLEN];
    char path[MAXLINKLEN];
    char resource_name[MAXFILENAME]; // current file name, format: <domain>_<path>
    
	while (1) {
        int clientfd = accept(proxy->listenfd, NULL, NULL);
        if (clientfd < 0) {
            printf("Client connection failed\n");
            continue;        
		}

        memset(buffer, 0, sizeof(buffer));        
        int n = recv(clientfd, buffer, MAXGETLEN, 0);
        buffer[n] = '\0';
        
        if (n > 0) {
            printf("\n----- RECIEVED -----\n%s", buffer);    
        }

        parse_url(proxy, buffer, domain, path, resource_name);

        if (use_cache(proxy, resource_name, clientfd) == SUCCESS) {
            printf("Cache hit on %s\n", resource_name);
        } else {
            printf("Cache miss of %s\n", resource_name); 
			if (contact_host(proxy, resource_name, domain, path, clientfd) == FAIL) {
        		close(clientfd);
				continue;
			}	
        }

		printf("Data sent\n");
        close(clientfd);
    } 
}

/*
 * Open socket for communication with client.
 *
 * @return 0 if successful, 1 otherwise
 */
int open_listen_socket(Proxy* proxy){ 
    proxy->listenfd = socket(AF_INET, SOCK_STREAM, 0); 
    if (proxy->listenfd == -1) { 
        printf("Proxy socket creation failed: %s\n", strerror(errno)); 
        return 1; 
    } else {
        printf("Proxy socket successfully created\n"); 
    }
	
	struct sockaddr_in host_addr;
    host_addr.sin_family = AF_INET; 
    host_addr.sin_addr.s_addr = inet_addr(proxy->ip);
    host_addr.sin_port = htons(proxy->port);
    
    if (bind(proxy->listenfd, (struct sockaddr*) &host_addr, sizeof(host_addr)) < 0) {
        perror("Socket bind failed\n");
        return 1;
    }  
 
	return 0; 
}

/*
 * Seperates the domain and path sections of the URL in the GET request.
 * Updates resource_name based on that domain and path.
 * 
 * @return 0 if success, 1 otherwise
 */
int parse_url(Proxy* proxy, char* get_req, char* domain, char* path, char* resource_name){
    memset(domain, 0, MAXDOMAINLEN);
    memset(path, 0, MAXLINKLEN);

    char* domain_start = strstr(get_req, "://");
    if (domain_start == NULL) { return 1; }
    domain_start += 3;

    char* url_end = strchr(domain_start, ' ');
    if (url_end == NULL) { return 1; }

    char* path_start = strchr(domain_start, '/');

    if (path_start != NULL && path_start < url_end) {
        strncpy(domain, domain_start, path_start - domain_start);
        strncpy(path, path_start, url_end - path_start);
    } else {
        strncpy(domain, domain_start, url_end - domain_start);
        strcpy(path, "/");
    } 
    
	snprintf(resource_name, MAXFILENAME, 
            "./cache/%s%s", domain, path);

	for (int i = strlen("./cache/"); resource_name[i] != '\0'; i++) {
        if (resource_name[i] == '/') {
            resource_name[i] = '_';
        }
    }
	     
    return 0;
}

/*
 * Attempts to create a socket for communication with host.
 *
 * @return 0 if successful, 1 otherwise
 */
int open_host_socket(Proxy* proxy) {
    proxy->hostfd = socket(AF_INET, SOCK_STREAM, 0); 
    
    if (proxy->hostfd == -1) { 
        printf("Socket creation failed: %s\n", strerror(errno)); 
        return 1; 
    } else {
        printf("Socket successfully created\n"); 
    }

	return 0;
}

/* 
 * Attempts to connect to the host server.
 *
 * @return 0 if successful, 1 otherwise
 */
int connect_to_host(Proxy* proxy, char* domain) {
    struct sockaddr_in servaddr; 
    bzero(&servaddr, sizeof(servaddr)); 
    servaddr.sin_family = AF_INET; 

    struct hostent* server = gethostbyname(domain);
    if (server == NULL) {
        printf("No such host %s\n", domain);
        close(proxy->hostfd);
        return 1;
    }
    struct in_addr** addr_list = (struct in_addr**) server->h_addr_list;
    servaddr.sin_addr = *addr_list[0];
    servaddr.sin_port = htons(PORT); 

    if (connect(proxy->hostfd, (struct sockaddr*) &servaddr, sizeof(servaddr)) != 0) { 
        printf("Connection with host server failed: %s\n", strerror(errno)); 
        return 1; 
    } else {
        printf("Connected to host server\n"); 
    }

	return 0;
}

/*
 * Sends GET request to host server.
 *
 * @return 0 if successful, 1 otherwise
 */
int request_from_host(Proxy* proxy, char* domain, char* path){
    char request[4096];
    
    snprintf(request, sizeof(request),
            "GET %s HTTP/1.1\r\n"
            "Host: %s \r\n"
            "User-Agent: MyOwnBrowser 1.0\r\n"
            "Connection: close\r\n"
            "\r\n", 
            path, domain);

    if (write(proxy->hostfd, request, strlen(request)) < 0) {
        printf("Cannot send: %s\n", strerror(errno));
        close(proxy->hostfd);
        return 1;
    }

	return 0;
}

/*
 * Recives HTTP response from host and writes it to file.
 *
 * @return 0 if successful, 1 otherwise
 */
int get_from_host(Proxy* proxy, char* resource_name, int clientfd) {  
    int fd = open(resource_name, O_WRONLY | O_APPEND | O_CREAT, 0700);
    if (fd < 0){
        printf("Could not create cache file\nEnsure /cache directory exists\n");
        close(fd);
        return 1;
    }

    int n;
    char buffer[MAXLINE];
    while ((n = read(proxy->hostfd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';
        write(fd, buffer, n);

        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n");
    		close(fd);
            return 1;
        }
    }

    close(fd);

    if (n < 0) {
        printf("Failed to read from socket: %s\n", strerror(errno));
		return 1;
    }

    cache_update(proxy, resource_name);
	return 0;
}

/*
 * Try to contact host server if there is a cache miss.
 *
 * @return 0 if successful, 1 otherwise
 */
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int clientfd) {
	if (open_host_socket(proxy) || connect_to_host(proxy, domain) || request_from_host(proxy, domain, path) || get_from_host(proxy, resource_name, clientfd)) { 
    	char msg[] = "HTTP/1.1 504 Bad Gateway\r\n"
					 "Content-Type: text/plain\r\n\r\n"
					 "Proxy failed to communicate with host server.";
		send(clientfd, msg, sizeof(msg), 0);
        printf("Failure message sent\n"); 
		return 1;		
	}

	return 0;
}

/*
 * Attempt to read from cache file and send to client.
 *
 * @return 0 if cache hit and successful, 1 otherwise
 */
int use_cache(Proxy* proxy, char* resource_name, int clientfd) {
    int fd = open(resource_name, O_RDONLY);
    if (fd < 0) {
        return 1;
	}

    int n;
    char buffer[MAXLINE];
    while ((n = read(fd, buffer, MAXLINE - 1)) > 0) {
        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n"); 
            return 1;
        }
    }

    close(fd);
    return 0;
}

/*
 * Adds a new file to the cache. Uses FIFO replacement.
 */
void cache_update(Proxy* proxy, char* resource_name) {
    int* index = &(proxy->cache_index);

    if (proxy->cache == NULL){
        proxy->cache = calloc(MAXCACHE, sizeof(char*));
		MEMCHECK(proxy->cache);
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
    memcpy(proxy->cache[*index], resource_name, strlen(resource_name));
    printf("Added %s\n", resource_name);   
 
    *index = (*index + 1) % MAXCACHE;
}

/*
 * Deletes ./cache directory.
 */
void delete_cache() { 
    system("mkdir -p cache");
    system("rm -rf ./cache/*");
}
