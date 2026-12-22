#ifndef PROXY_H
#define PROXY_H

#include "common.h"

#include <semaphore.h>

#define MAXGETLEN 4096
#define MAXFILENAME 4096

#define MAX_CLIENTS 10
#define CLIENT_TIMEOUT 20
#define HOST_TIMEOUT 10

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

extern sem_t client_sem;

void recieve_requests(Proxy* proxy);
void thread(void* args);
int open_listen_socket(Proxy* proxy);

int validate_req(char* req, int clientfd);
void send_status(int code, int clientfd);
int parse_url(Proxy* proxy, char* get_req, char* domain, char* path, char* resource_name);
int parse_status_code(char* response);

int get_host_socket(int* hostfd);
int connect_to_host(Proxy* proxy, int hostfd, char* domain);
int request_from_host(Proxy* proxy, int hostfd, char* buffer);
int get_from_host(Proxy* proxy, char* resource_name, int hostfd, int clientfd);
int contact_host(Proxy* proxy, char* resource_name, char* domain, char* path, int hostfd, int clientfd, char* buffer);

int use_cache(Proxy* proxy, char* resource_name, int clientfd);
void cache_update(Proxy* proxy, char* resource_name);
void delete_cache();

#endif
