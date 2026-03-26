CC=gcc
FLAG=-Wall

all: browser proxy

browser: browser.o
	$(CC) $(FLAG) browser.o -o browser

browser.o: browser.c
	$(CC) $(FLAG) -c browser.c 

proxy: proxy.o
	$(CC) $(FLAG) proxy.o -o proxy 

proxy.o: proxy.c
	$(CC) $(FLAG) -c proxy.c

clean:
	rm -f *.o browser proxy
