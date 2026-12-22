#include "proxy.h"

#include <fcntl.h>

/*
 * Tries to find the file in the cache folder and send it.
 *
 * @param proxy the main struct
 * @param resource_name the file to look for
 * @param clientfd the browser's socket
 * @return SUCCESS if hit, FAIL if miss
 */
int use_cache(Proxy* proxy, char* resource_name, int clientfd) {
    int fd = open(resource_name, O_RDONLY);
    if (fd < 0) {
        return FAIL;
    }

    int n;
    char buffer[MAXLINE];
    while ((n = read(fd, buffer, MAXLINE - 1)) > 0) {
        if (send(clientfd, buffer, n, 0) < 0) {
            printf("Failed to send to client\n");
            close(fd);
            return FAIL;
        }
    }

    close(fd);
    return SUCCESS;
}

/*
 * Adds a filename to the cache list and deletes the oldest file if full.
 *
 * @param proxy the main struct
 * @param resource_name the name of the file to add
 */
void cache_update(Proxy* proxy, char* resource_name) {
    int* index = &(proxy->cache_index);

    if (proxy->cache == NULL) {
        proxy->MAXCACHE = 1024;
        proxy->cache = calloc(proxy->MAXCACHE, sizeof(char*));
        MEMCHECK(proxy->cache);
        *index = 0;
    }

    if (*index >= proxy->MAXCACHE) {
        int old_size = proxy->MAXCACHE;
        proxy->MAXCACHE *= 1.5;

        char** temp = realloc(proxy->cache, proxy->MAXCACHE * sizeof(char*));
        MEMCHECK(temp);
        proxy->cache = temp;

        for (int i = old_size; i < proxy->MAXCACHE; i++) {
            proxy->cache[i] = NULL;
        }
    }

    if (proxy->cache[*index] != NULL) {
        remove(proxy->cache[*index]);
        free(proxy->cache[*index]);
    }

    proxy->cache[*index] = strdup(resource_name);
    MEMCHECK(proxy->cache[*index]);

    (*index)++;
}

/*
 * Deletes ./cache directory.
 */
void delete_cache() {
    system("mkdir -p cache");
    system("rm -rf ./cache/*");
}
