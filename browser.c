/* browser.c
 * Cyrus McCollim
 * A simple HTTP browser.
 * Input: Proxy IP & Port (opt), URLs
 * Output: Status, Header or Text-Data from HTTP Get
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
#include <signal.h>

#define MAXLINE 512 
#define MAXLINKLEN 2048
#define MAXHISTORY 10
#define MAXDOMAINLEN 256
#define PORT 80

#define FAIL 0
#define SUCCESS 1

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

typedef struct Browser {
    int sockfd; 

    char url[MAXLINKLEN]; // current page URL
    char domain[MAXDOMAINLEN]; // current domain
    char path[MAXLINKLEN];  // current path
    
    char* page_data; // current http get response
    char** page_links; // current first few links from current page
    char** history; // history of visited pages
    int history_index; // index of user position in history
     
    int use_proxy; // boolean
    int connected;
    int proxy_port; 
    char* proxy_ip;

} Browser;

void get_url(Browser* browser);
void parse_url(Browser* browser);

void open_socket(Browser* browser);
int connect_server(Browser* browser);
int request(Browser* browser);
void recieve(Browser* browser);
int get_content_length(char* response);

void print(Browser* browser);
void print_navigation(Browser* browser);

void refresh_page(Browser* browser);
void new_page(Browser* browser);
int ensure_connection(Browser* browser);
void parse_page_links(Browser* browser);

int forward(Browser* browser);
int backward(Browser* browser);
void click_link(int choice, Browser* browser);
void history_add(char* new, Browser* browser);

void free_page_data(Browser* browser);
void free_page_links(Browser* browser);
void free_history(Browser* browser);

/*
 * Entry to program.
 */
int main(int argc, char* argv[]){ 
    signal(SIGPIPE, SIG_IGN); // prevent crash if socket issue
    Browser* browser = calloc(1, sizeof(Browser));
    browser->sockfd = -1;
    browser->connected = 0;

    browser->use_proxy = 0;
    if (argc == 3) {
	    browser->use_proxy = 1;
        browser->proxy_ip = argv[1];
        browser->proxy_port = atoi(argv[2]);
    }
	
    new_page(browser);

    char choice[100];
    while (1) {
        print_navigation(browser);
        
        input:
        char* ret = fgets(choice, 100, stdin);
        INPUTCHECK(ret);
        choice[1] = '\0';
        
        // Exit
        if (!strcmp(choice, "E") || !strcmp(choice, "e")) {
            break;
        // Refresh
        } else if (!strcmp(choice, "R") || !strcmp(choice, "r")) {
            refresh_page(browser);
        // New
        } else if (!strcmp(choice, "N") || !strcmp(choice, "n")) {
            new_page(browser);
        // Back
        } else if (!strcmp(choice, "<")) {
            if (backward(browser)) {
                printf("Can't go back\n");
                goto input;
            }
        // Forward
        } else if (!strcmp(choice, ">")) {
            if (forward(browser)) {
                printf("Can't go forward\n");
                goto input;
            }
        // Page Links
        } else if (choice[0] >= '0' && choice[0] <= '9') {
            click_link(atoi(choice), browser);
        // Default
        } else {
            printf("Not an option\n");
            goto input;
        }
    }

    printf("Closing connection\n"); 
    close(browser->sockfd);
    free_page_data(browser);
    free_page_links(browser);
    free_history(browser);

    return 0;
} 

/* 
 * Executes functions to display a brand new page.
 */
void new_page(Browser* browser) {
    system("clear");
    get_url(browser);
    parse_url(browser);

    if (ensure_connection(browser) == FAIL) {
        return;
    }
    
    if (request(browser) == FAIL) {
        browser->connected = 0; 
        if (ensure_connection(browser) == SUCCESS) {
            request(browser);
        } else {
            return;
        }
    }

    recieve(browser);
    print(browser);
    parse_page_links(browser);
}

/*
 * Refreshes page by re-creating socket and re-executing functions.
 */
void refresh_page(Browser* browser) {
    system("clear");
    
    request(browser);
    recieve(browser);
        
    if (browser->page_data == NULL || strlen(browser->page_data) == 0) {
        printf("Reconnecting due to lost connection\n");
        
        close(browser->sockfd);
        browser->sockfd = -1;
        browser->connected = 0;

        open_socket(browser);
        connect_server(browser);
        request(browser);
        recieve(browser);
    } 
 
    print(browser);
    parse_page_links(browser);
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
 * Requests URL from user.
 */
void get_url(Browser* browser) {
    memset(browser->url, '\0', sizeof(browser->url));
    printf("-- HTTP URL: ");
    
    char* ret = fgets(browser->url, sizeof(browser->url), stdin);
    INPUTCHECK(ret);
    
    browser->url[strcspn(browser->url, "\n")] = '\0';
    history_add(browser->url, browser);
}

/*
 * Seperates the browser->domain and browser->path sections of the URL for use in GET request.
 */
void parse_url(Browser* browser){
    memset(browser->domain, 0, sizeof(browser->domain));
    memset(browser->path, 0, sizeof(browser->path));

    char* domain_start;

    if (strstr(browser->url, "://") != NULL) {
        domain_start = strstr(browser->url, "://") + 3;
    } else {
        domain_start = browser->url;
    }

    char* path_start = strchr(domain_start, '/');

    if (path_start != NULL) {
        int domain_len = path_start - domain_start;
        int max = (domain_len < sizeof(browser->domain) - 1) ? domain_len : sizeof(browser->domain) - 1; 
        strncpy(browser->domain, domain_start, max);
        strncpy(browser->path, path_start, sizeof(browser->path) - 1);
    } else {
        strncpy(browser->domain, domain_start, sizeof(browser->domain) - 1);
        strcpy(browser->path, "/");
    }
}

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
        }
    }
}

/*
 * Searches for hyperlinks in text-data and adds them to list.
 */
void parse_page_links(Browser* browser) {
    free_page_links(browser);
    browser->page_links = calloc(MAXHISTORY, sizeof(char*));
    MEMCHECK(browser->page_links);

    int i = 0;
    char* ptr = browser->page_data;

    while ((ptr = strstr(ptr, "<a href=\"http")) != NULL && i < MAXHISTORY) {
        int max_length = 1024;
        int curr_char = 0;

        browser->page_links[i] = malloc(max_length * sizeof(char));
        MEMCHECK(browser->page_links[i]);

        ptr += strlen("<a href=\"");
        while (*ptr != '"'){
            if (curr_char + 1 > max_length - 1) {
                max_length *= 2;
                browser->page_links[i] = realloc(browser->page_links[i], max_length * sizeof(char));
                MEMCHECK(browser->page_links[i]);
            }

            browser->page_links[i][curr_char] = *ptr;
            ptr++;
            curr_char++;
        }

        browser->page_links[i][curr_char] = '\0';
        i++;
    }
}

/*
 * Prints header or text-data from HTTP response, depending on availability.
 */
void print(Browser* browser) {
    if (strstr(browser->page_data, " 200 ") == NULL) {
        char* eol = strstr(browser->page_data, "\r\n");
		if (eol) *eol = '\0';
    	printf("-------------------- %s --------------------\n\n%s\n-------------------- %s --------------------\n\n", browser->url, browser->page_data, browser->url);
		if (eol) *eol = '\r';
        return;
    } 

	char* body_start = browser->page_data; 
    char* header_end = strstr(browser->page_data, "\r\n\r\n");
    if (strstr(browser->page_data, "Content-Type: text") != NULL && header_end != NULL) {
        body_start = header_end + 4;
    }

    printf("-------------------- %s --------------------\n\n%s\n-------------------- %s --------------------\n\n", browser->url, body_start, browser->url);
}

/* 
 * Prints menu of next available options for user.
 */
void print_navigation(Browser* browser) {
    printf("E: EXIT\nR: REFRESH\nN: NEW\n");

    if (browser->history_index > 0 && browser->history[browser->history_index-1] != NULL) {
        printf("<: BACK\n");
    }

    if (browser->history_index < MAXHISTORY-1 && browser->history[browser->history_index+1] != NULL) {
        printf(">: FORWARD\n");
    }

    for (int j = 0; j < MAXHISTORY; j++) {
        if (browser->page_links[j] != NULL) {
            printf("%d: %s\n", j, browser->page_links[j]);
        }
    }
}

/*
 * Visits the URL in the previous browser->history entry.
 */
int backward(Browser* browser) {
    if (browser->history_index - 1 < 0) {
        return 1;
    }
    
    if (browser->history[browser->history_index - 1] != NULL) {
        browser->history_index--;
        memset(browser->url, '\0', sizeof(browser->url));
        memcpy(browser->url, browser->history[browser->history_index], strlen(browser->history[browser->history_index]));
        parse_url(browser);
        refresh_page(browser);
        return 0;
    }
    
    return 1;
}

/* 
 * Visits the URL in the subsequent browser->history entry.
 *
 * @return 0 if successful, 1 if not possible
 */
int forward(Browser* browser) {
    if (browser->history_index + 1 > MAXHISTORY - 1) {
        return 1;
    }

    if (browser->history[browser->history_index + 1] != NULL) {
        browser->history_index++;
        memset(browser->url, '\0', sizeof(browser->url));
        memcpy(browser->url, browser->history[browser->history_index], strlen(browser->history[browser->history_index]));
        parse_url(browser);
        refresh_page(browser);
        return 0;
    }   

    return 1;
}

/*
 * Visits a hyperlink on the current page.
 * 
 * @param link_num index of the link to click within browser->page_links
 */
void click_link(int link_num, Browser* browser) {
    if (browser->page_links != NULL && browser->page_links[link_num] != NULL) {
        memset(browser->url, '\0', sizeof(browser->url));
        memcpy(browser->url, browser->page_links[link_num], strlen(browser->page_links[link_num]));
        history_add(browser->page_links[link_num], browser);
        parse_url(browser);
        refresh_page(browser);
    }
}

/*
 * Adds a new URL to the browser->history.
 *
 * @param new_link the browser->url to add to browser->history
 * @return 0 if successful, 1 if not possible
 */
void history_add(char* new_link, Browser* browser) {
    if (browser->history == NULL){
        browser->history = malloc(MAXHISTORY * sizeof(char*));
        browser->history_index = -1;
        for (int i = 0; i < MAXHISTORY; i++) {
            browser->history[i] = NULL;
        }
    }
    
    browser->history_index++;    
   
    if (browser->history_index >= MAXHISTORY) {
        browser->history_index = MAXHISTORY - 1;
        free(browser->history[0]);
        for (int i = 0; i < MAXHISTORY - 1; i++) {
            browser->history[i] = browser->history[i+1];
        }
        browser->history[MAXHISTORY - 1] = NULL;
    }
 
    if (browser->history[browser->history_index] == NULL) {
        browser->history[browser->history_index] = malloc(MAXLINKLEN * sizeof(char));
        MEMCHECK(browser->history[browser->history_index]);
    }

    memset(browser->history[browser->history_index], '\0', MAXLINKLEN);
    memcpy(browser->history[browser->history_index], new_link, strlen(new_link));
}

/*
 * Frees memory allocated for current HTTP response.
 */
void free_page_data(Browser* browser) {
    if (browser->page_data != NULL) {
        free(browser->page_data);
        browser->page_data = NULL;
    }
}

/*
 * Frees memory allocated for current page links.
 */
void free_page_links(Browser* browser) {
    if (browser->page_links != NULL) {
        for (int i = 0; i < MAXHISTORY; i++) {
            if (browser->page_links[i] != NULL) {
                free(browser->page_links[i]);
                browser->page_links[i] = NULL;
            } 
        }
        free(browser->page_links);
        browser->page_links = NULL;
    }
}

/*
 * Frees memory allocated for browser->history array.
 */
void free_history(Browser* browser) {
    if (browser->history != NULL) {
        for (int i = 0; i < MAXHISTORY; i++) {
            if (browser->history[i] != NULL) {
                free(browser->history[i]);
                browser->history[i] = NULL;
            }
        }
        free(browser->history);
        browser->history = NULL;
    }
}
