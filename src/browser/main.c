/* browser.c
 * Cyrus McCollim
 * A simple HTTP browser.
 * Input: Proxy IP & Port (opt), URLs
 * Output: Status, Header or Text-Data from HTTP Get
 */

#include "browser.h"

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
