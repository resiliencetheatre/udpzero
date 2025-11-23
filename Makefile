CC      = gcc
CFLAGS  = -Wall -Wextra -O2
LDFLAGS =

# Target executable
TARGETS = udp_fullduplex_proxy

# Source file
SRC_FULLDUPLEX = udp_fullduplex_proxy.c

.PHONY: all clean install uninstall

all: $(TARGETS)

udp_fullduplex_proxy: $(SRC_FULLDUPLEX)
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(TARGETS)

install: all
	install -m 755 udp_fullduplex_proxy /usr/local/bin/

uninstall:
	rm -f /usr/local/bin/udp_fullduplex_proxy
