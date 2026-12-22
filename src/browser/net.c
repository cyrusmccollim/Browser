#include "browser.h"

/*
 * Attempts to create a new socket.
 */
void open_socket(Browser* browser) {
    if (browser->sockfd != -1) return;

    browser->sockfd = socket(AF_INET, SOCK_STREAM, 0);

    if (browser->sockfd == -1) {
        printf("Socket creation failed: %s\n", strerror(errno));
        exit(0);
    } else {
        printf("Socket successfully created\n");
    }
}

/*
 * Attempts to connect to the host server.
 *
 * @return SUCCESS or FAIL
 */
int connect_server(Browser* browser) {
    if (browser->connected) {
        return SUCCESS;
    }

    if (browser->sockfd == -1) {
        open_socket(browser);
    }

    struct sockaddr_in servaddr;
    bzero(&(servaddr), sizeof(servaddr));
    servaddr.sin_family = AF_INET;

    if (browser->use_proxy) {
        servaddr.sin_addr.s_addr = inet_addr(browser->proxy_ip);
        servaddr.sin_port = htons(browser->proxy_port);
    } else {
        struct hostent* server = gethostbyname(browser->domain);
        if (server == NULL) {
            printf("No such host %s\n", browser->domain);
            close(browser->sockfd);
            return FAIL;
        }
        struct in_addr** addr_list = (struct in_addr**) server->h_addr_list;
        servaddr.sin_addr = *addr_list[0];
        servaddr.sin_port = htons(PORT);
    }

    if (connect(browser->sockfd, (struct sockaddr*)&(servaddr), sizeof(servaddr)) != 0) {
        printf("Connection with server failed: %s\n", strerror(errno));
        browser->connected = 0;
        return FAIL;
    } else {
        browser->connected = 1;
        printf("Connected to server\n");
        return SUCCESS;
    }
}

/*
 * Makes sure browser has connection with proxy.
 */
int ensure_connection(Browser* browser) {
    if (browser->connected) {
        return SUCCESS;
    }

    if (browser->sockfd != -1) {
        close(browser->sockfd);
        browser->sockfd = -1;
    }

    browser->connected = 0;

    return connect_server(browser);
}

/*
 * Sends GET request to server.
 *
 * @return SUCCESS or FAIL
 */
int request(Browser* browser){
    char request[4096];

    char* connection_type = (browser->use_proxy)? "keep-alive" : "close";

    snprintf(request, sizeof(request),
        "GET http://%s%s HTTP/1.1\r\n"
        "Host: %s \r\n"
        "User-Agent: MyOwnBrowser 1.0\r\n"
        "Connection: %s\r\n"
        "\r\n",
        browser->domain, browser->path, browser->domain, connection_type);

    if (write(browser->sockfd, request, strlen(request)) < 0) {
        printf("Cannot send: %s\n",strerror(errno));
        close(browser->sockfd);
        browser->sockfd = -1;
        browser->connected = 0;
        return FAIL;
    }

    return SUCCESS;
}

/*
 * Parse header for data length
 *
 * @return bytes length of content
 */
int get_content_length(char* response) {
    char* ptr = strcasestr(response, "Content-Length:");

    if (ptr != NULL) {
        int length = 0;
        if (sscanf(ptr + 15, "%d", &length) == 1) {
            return length;
        }
    }
    return -1;
}

/*
 * Checks if the response body is sent in chunks.
 *
 * @return 1 if chunked, 0 if not
 */
int is_chunked(char* response) {
    if (strcasestr(response, "Transfer-Encoding: chunked") != NULL) {
        return 1;
    }
    return 0;
}

/*
 * Recives HTTP response from server and writes it to memory.
 */
void recieve(Browser* browser) {
    char buffer[MAXLINE];
    int n;
    int size = 4096;
    int write_index = 0;

    free_page_data(browser);
    browser->page_data = malloc(size * sizeof(char));
    MEMCHECK(browser->page_data);
    browser->page_data[0] = '\0';

    int header_recieved = 0;
    int len = -1;
    int header_len = 0;

    while ((n = read(browser->sockfd, buffer, MAXLINE - 1)) > 0) {
        buffer[n] = '\0';

        while (size < write_index + n + 1){
            size *= 2;
            browser->page_data = realloc(browser->page_data, size * sizeof(char));
            MEMCHECK(browser->page_data);
        }

        memcpy(browser->page_data + write_index, buffer, n);
        write_index += n;
        browser->page_data[write_index] = '\0';

        if (!header_recieved) {
            char* header_end = strstr(browser->page_data, "\r\n\r\n");
            if (header_end != NULL) {
                header_recieved = 1;
                header_len = (header_end - browser->page_data) + strlen("\r\n\r\n");
                len = get_content_length(browser->page_data);
            }
        }

        if (header_recieved) {
            int body_received = write_index - header_len;
            if (len != -1 && body_received >= len) {
                break;
            }
            char* last_chunk = strstr(browser->page_data, "\r\n0\r\n\r\n");
            if (is_chunked(browser->page_data) && last_chunk != NULL) {
                break;
            }
        }
    }
}
