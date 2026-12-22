#include "browser.h"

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

