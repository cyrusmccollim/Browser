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
int validate_req(char* req, int clientfd);
void send_status(int code, int clientfd);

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
   	printf("Proxy IP: %s, Port: %d\nWaiting\n", proxy->ip, proxy->port);
    
    if (listen(proxy->listenfd, 1) < 0) {
        perror("Listen failed\n");
        return;
    }

	char buffer[MAXGETLEN];
    char domain[MAXDOMAINLEN];
    char path[MAXLINKLEN];
    char resource_name[MAXFILENAME]; // current file name, format: <domain>_<path>
    
	while (1) {
		struct sockaddr_in client_addr;
		socklen_t client_len = sizeof(client_addr);
		int clientfd = accept(proxy->listenfd, (struct sockaddr*) &client_addr, &client_len);
		if (clientfd < 0) {
            printf("Client connection failed\n");
            continue;        
		}
		
		printf("\nNew request\nClient IP: %s, Port: %d\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

        memset(buffer, 0, sizeof(buffer));        
        int n = recv(clientfd, buffer, MAXGETLEN, 0);
        buffer[n] = '\0';
        
        if (n > 0) {
            printf("\n----- RECIEVED -----\n%s", buffer);    
        }
		
		if (validate_req(buffer, clientfd) == FAIL) {
			send_status(400, clientfd); 
            close(clientfd);
			continue;		
		}

        if (parse_url(proxy, buffer, domain, path, resource_name) == FAIL) {
            send_status(400, clientfd);
            close(clientfd);
            continue;
        }
        
        printf("Requested URL: %s%s\n", domain, path);

        if (use_cache(proxy, resource_name, clientfd) == SUCCESS) {
            printf("Cache hit on %s\n", resource_name);
        } else {
            printf("Cache miss of %s\n", resource_name); 
			if (contact_host(proxy, resource_name, domain, path, clientfd) == FAIL) {
        		send_status(504, clientfd);
                close(clientfd);
				continue;
			}	
        }

		printf("Data sent\n");
        close(clientfd);
    } 
}

/*
 * Sends an HTTP error.
 *
 * @param code the status code
 * @param clientfd where to send
 */
void send_status(int code, int clientfd){
    char* msg;

    switch (code) {
        case 400:
            msg = "HTTP/1.1 400 Bad Request\r\n\r\nRequest is not HTTP/1.1 GET\0";
            send(clientfd, msg, strlen(msg), 0);
            printf("Bad request\nError 400 sent\n"); 
            break;
        case 504:
            msg = "HTTP/1.1 504 Bad Gateway\r\n\r\nFailed to communicate with host\0";
		    send(clientfd, msg, strlen(msg), 0);
            printf("Bad gateway\nError 504 sent\n");
            break;
        default:
            msg = "HTTP/1.1 500 Server Error\r\n\r\nUnknown error occurred\0";
		    send(clientfd, msg, strlen(msg), 0);
            printf("Server error\nError 500 sent\n");
            break;
    } 
}

/*
 * Parses data from client and handles an invalid HTTP/1.1 GET request.
 *
 * @return SUCCESS is valid, FAIL otherwise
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
 * Open socket for communication with client.
 *
 * @return SUCCESS if successful, FAIL otherwise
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
    host_addr.sin_addr.s_addr = inet_addr(proxy->ip);
    host_addr.sin_port = htons(proxy->port);
    
    if (bind(proxy->listenfd, (struct sockaddr*) &host_addr, sizeof(host_addr)) < 0) {
        perror("Socket bind failed\n");
        return FAIL;
    }  
 
	return SUCCESS; 
}

/*
 * Seperates the domain and path sections of the URL in the GET request.
 * Updates resource_name based on that domain and path.
 * 
 * @return SUCCESS if success, FAIL otherwise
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
 * Attempts to create a socket for communication with host.
 *
 * @return SUCCESS if successful, FAIL otherwise
 */
int open_host_socket(Proxy* proxy) {
    proxy->hostfd = socket(AF_INET, SOCK_STREAM, 0); 
    
    if (proxy->hostfd == -1) { 
        printf("Socket creation failed: %s\n", strerror(errno)); 
        return FAIL; 
    } else {
        printf("Socket successfully created\n"); 
    }

	return SUCCESS;
}

/* 
 * Attempts to connect to the host server.
 *
 * @return SUCCESS if successful, FAIL otherwise
 */
int connect_to_host(Proxy* proxy, char* domain) {
    struct sockaddr_in servaddr; 
    bzero(&servaddr, sizeof(servaddr)); 
    servaddr.sin_family = AF_INET; 

    struct hostent* server = gethostbyname(domain);
    if (server == NULL) {
        printf("No such host %s\n", domain);
        close(proxy->hostfd);
        return FAIL;
    }
    struct in_addr** addr_list = (struct in_addr**) server->h_addr_list;
    servaddr.sin_addr = *addr_list[0];
    servaddr.sin_port = htons(PORT); 

    if (connect(proxy->hostfd, (struct sockaddr*) &servaddr, sizeof(servaddr)) != 0) { 
        printf("Connection with host server failed: %s\n", strerror(errno)); 
        return FAIL; 
    } else {
        printf("Connected to host server\n"); 
    }

	return SUCCESS;
}

/*
 * Sends GET request to host server.
 *
 * @return SUCCESS if successful, FAIL otherwise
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
        return FAIL;
    }

	return SUCCESS;
}

/*
 * Recives HTTP response from host and writes it to file.
 *
 * @return SUCCESS if successful, FAIL otherwise
 */
int get_from_host(Proxy* proxy, char* resource_name, int clientfd) {  
    int fd = open(resource_name, O_WRONLY | O_APPEND | O_CREAT, 0700);
    if (fd < 0){
        printf("Could not create cache file\nEnsure /cache directory exists\n");
        close(fd);
        return FAIL;
    }

    int n;
    char buffer[MAXLINE];
    while ((n = read(proxy->hostfd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';
        write(fd, buffer, n);

        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n");
    		close(proxy->hostfd);
            close(fd);
            return FAIL;
        }
    }

    close(proxy->hostfd);
    close(fd);

    if (n < 0) {
        printf("Failed to read from socket: %s\n", strerror(errno));
		return FAIL;
    }

    cache_update(proxy, resource_name);
	return SUCCESS;
}

/*
 * Try to contact host server if there is a cache miss.
 *
 * @return SUCCESS if successful, FAIL otherwise
 */
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int clientfd) {
	if (open_host_socket(proxy) || connect_to_host(proxy, domain) || request_from_host(proxy, domain, path) || get_from_host(proxy, resource_name, clientfd)) { 
        return FAIL;		
	}

	return SUCCESS;
}

/*
 * Attempt to read from cache file and send to client.
 *
 * @return SUCCESS if cache hit and successful, FAIL otherwise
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
            return FAIL;
        }
    }

    close(fd);
    return SUCCESS;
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
