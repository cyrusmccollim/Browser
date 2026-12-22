CC=gcc
FLAG=-Wall -Isrc

BROWSER_SRC=src/browser/main.c src/browser/page.c src/browser/net.c src/browser/history.c
PROXY_SRC=src/proxy/main.c src/proxy/http.c src/proxy/host.c src/proxy/cache.c

all: browser proxy

browser: $(BROWSER_SRC) src/browser/browser.h src/common.h
	$(CC) $(FLAG) $(BROWSER_SRC) -o browser

proxy: $(PROXY_SRC) src/proxy/proxy.h src/common.h
	$(CC) $(FLAG) $(PROXY_SRC) -o proxy -pthread

clean:
	rm -f browser proxy
