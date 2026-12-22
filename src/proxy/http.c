#include "proxy.h"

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
