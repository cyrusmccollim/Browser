#include "proxy.h"

#include <fcntl.h>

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
