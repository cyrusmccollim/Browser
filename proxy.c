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
    int port; // proxy's port
    char* ip; // proxy's ip
  
    char domain[MAXDOMAINLEN]; // current domain
    char path[MAXLINKLEN]; // current path

    char** cache; // list of file names in cache
    int cache_index; // next index for cache add
    
	int clientfd;
    int hostfd;
    struct sockaddr_in client_addr;
    struct sockaddr_in host_addr;
} Proxy;

void recieve_requests(Proxy* proxy);
int open_client_socket(Proxy* proxy);
int parse_url(Proxy* proxy, char* get_req, char* resource_name);

int open_host_socket(Proxy* proxy);
int connect_to_host(Proxy* proxy);
int request_to_host(Proxy* proxy);
int contact_host_server(Proxy* proxy, char* resource_name, int cfd);
int recieve_from_host(Proxy* proxy, char* resource_name, int cfd);

int try_use_cached(Proxy* proxy, char* resource_name, int cfd);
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
    
	open_client_socket(proxy);
    recieve_requests(proxy);

    close(proxy->clientfd);
}

/*
 * The main loop for listening to requests and handling them.
 */
void recieve_requests(Proxy* proxy) {
    printf("Proxy waiting\nIP: %s, Port: %d\n", proxy->ip, proxy->port);
    
    if (listen(proxy->clientfd, 1) < 0) {
        perror("Listen failed\n");
        return;
    }

    char buffer[MAXGETLEN];
    char resource_name[MAXFILENAME]; // current file name, format: <domain>_<path>
    int n;
    int len = sizeof(proxy->client_addr);
    while (1) {
        int cfd = accept(proxy->clientfd, (struct sockaddr*) &(proxy->client_addr), (socklen_t*) &len);
        if (cfd < 0) {
            printf("Client connection failed\n");
            continue;        
		}

        memset(buffer, 0, sizeof(buffer));        
        n = recv(cfd, buffer, MAXGETLEN, 0);
        buffer[n] = '\0';
        
        if (n > 0) {
            printf("\n----- RECIEVED -----\n%s", buffer);    
        }

        parse_url(proxy, buffer, resource_name);

        if (try_use_cached(proxy, resource_name, cfd) == SUCCESS) {
            printf("Cache hit on %s\n", resource_name);
        } else {
            printf("Cache miss of %s\n", resource_name); 
			if (contact_host_server(proxy, resource_name, cfd) == FAIL) {
        		close(cfd);
				continue;
			}	
        }

		printf("Data sent\n");
        close(cfd);
    } 
}

/*
 * Open socket for communication with client.
 *
 * @return 0 if successful, 1 otherwise
 */
int open_client_socket(Proxy* proxy){ 
    proxy->clientfd = socket(AF_INET, SOCK_STREAM, 0); 
    if (proxy->clientfd == -1) { 
        printf("Proxy socket creation failed: %s\n", strerror(errno)); 
        return 1; 
    } else {
        printf("Proxy socket successfully created\n"); 
    }

    proxy->host_addr.sin_family = AF_INET; 
    proxy->host_addr.sin_addr.s_addr = inet_addr(proxy->ip);
    proxy->host_addr.sin_port = htons(proxy->port);
    
    if (bind(proxy->clientfd, (struct sockaddr*) &(proxy->host_addr), sizeof(proxy->host_addr)) < 0) {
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
int parse_url(Proxy* proxy, char* get_req, char* resource_name){
    memset(proxy->domain, 0, sizeof(proxy->domain));
    memset(proxy->path, 0, sizeof(proxy->path));

    char* domain_start = strstr(get_req, "://");
    if (domain_start == NULL) { return 1; }
    domain_start += 3;

    char* url_end = strchr(domain_start, ' ');
    if (url_end == NULL) { return 1; }

    char* path_start = strchr(domain_start, '/');

    if (path_start != NULL && path_start < url_end) {
        strncpy(proxy->domain, domain_start, path_start - domain_start);
        strncpy(proxy->path, path_start, url_end - path_start);
    } else {
        strncpy(proxy->domain, domain_start, url_end - domain_start);
        strcpy(proxy->path, "/");
    } 
    
	snprintf(resource_name, MAXFILENAME, 
            "./cache/%s_%s", proxy->domain, proxy->path + 1);
     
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
        exit(0); 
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
int connect_to_host(Proxy* proxy) {
    struct sockaddr_in servaddr; 
    bzero(&(servaddr), sizeof(servaddr)); 
    servaddr.sin_family = AF_INET; 

    struct hostent* server = gethostbyname(proxy->domain);
    if (server == NULL) {
        printf("No such host %s\n", proxy->domain);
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
int request_to_host(Proxy* proxy){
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
        return 1;
    }

	return 0;
}

/*
 * Recives HTTP response from host and writes it to file.
 *
 * @return 0 if successful, 1 otherwise
 */
int recieve_from_host(Proxy* proxy, char* resource_name, int cfd) {  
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

        if (send(cfd, buffer, n, 0) < 0) {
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
int contact_host_server(Proxy* proxy, char* resource_name, int cfd) {
	if (open_host_socket(proxy) || connect_to_host(proxy) || request_to_host(proxy) || recieve_from_host(proxy, resource_name, cfd)) { 
    	char msg[] = "HTTP/1.1 504 Bad Gateway\r\n"
					 "Content-Type: text/plain\r\n\r\n"
					 "Proxy failed to communicate with host server.";
		send(cfd, msg, sizeof(msg), 0);
        printf("Failure message sent\n"); 
		return 1;		
	}

	return 0;
}

/*
 * Read from cache file and send to client.
 *
 * @return 0 if cache hit and successful, 1 otherwise
 */
int try_use_cached(Proxy* proxy, char* resource_name, int cfd) {
    int fd = open(resource_name, O_RDONLY);
    if (fd < 0) {
        return 1;
	}

    int n;
    char buffer[MAXLINE];
    while ((n = read(fd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';
        write(fd, buffer, n);

        if (send(cfd, buffer, n, 0) < 0) {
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
