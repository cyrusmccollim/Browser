#ifndef COMMON_H
#define COMMON_H

#define _GNU_SOURCE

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
#define MAXDOMAINLEN 256
#define PORT 80

#define SUCCESS 0
#define FAIL 1

#define MEMCHECK(X) if (X == NULL) { perror("Memory failure\n"); exit(0); }
#define INPUTCHECK(X) if (X == NULL) { perror("Input failure\n"); exit(0); }

#endif
