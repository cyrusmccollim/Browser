#ifndef BROWSER_H
#define BROWSER_H

#include "common.h"

#define MAXHISTORY 10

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

void new_page(Browser* browser);
void refresh_page(Browser* browser);
void get_url(Browser* browser);
void parse_url(Browser* browser);
void parse_page_links(Browser* browser);
void print(Browser* browser);
void print_navigation(Browser* browser);

void open_socket(Browser* browser);
int connect_server(Browser* browser);
int ensure_connection(Browser* browser);
int request(Browser* browser);
void recieve(Browser* browser);
int get_content_length(char* response);
int is_chunked(char* response);

int forward(Browser* browser);
int backward(Browser* browser);
void click_link(int link_num, Browser* browser);
void history_add(char* new_link, Browser* browser);

void free_page_data(Browser* browser);
void free_page_links(Browser* browser);
void free_history(Browser* browser);

#endif
