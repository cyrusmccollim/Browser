#include "browser.h"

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
