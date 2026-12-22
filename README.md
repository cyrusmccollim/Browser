# Browser

A simple web browser and caching proxy server written in C.

## What it does

- **Browser:** a command-line HTTP client that fetches pages, with history and refresh
- **Proxy:** sits between the browser and the web, caching pages to disk for repeat visits
- **Concurrency:** handles multiple clients at once on persistent connections

## Usage

```bash
make
./proxy                      # prints its IP and port
./browser <proxy_ip> <port>  # or ./browser to go direct
```

HTTP only (no HTTPS), GET requests only.
