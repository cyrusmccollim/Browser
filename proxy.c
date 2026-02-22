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

#define MAXLINE 512 
#define MAXLINKLEN 2048
#define MAXHISTORY 10
#define MAXDOMAINLEN 256

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

int main() {
    srand(time(NULL));
    int proxy_port = (rand() % 3000) + 3000;   
    
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET; 
    server_addr.sin_family = inet_addr("127.0.0.1");
    server_addr.sin_family = htons(proxy_port);

    printf("Proxy running on IP: 127.0.0.1, Port: %d\n");

    wait_for_call();
}

int wait_for_call() {
    while (1) {
       
    } 
}
