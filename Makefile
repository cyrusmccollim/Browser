C=gcc
FLAG=-Wall


all: browser

server: browser.o
	$(CC) $(FLAG) server.o -o server

server.o: browser.c
	$(CC) $(FLAG) -c server.c 

clean:
	rm -f *.o browser
