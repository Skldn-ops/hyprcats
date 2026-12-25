CFLAGS ?= -O2 -Wall -Wextra -std=gnu11
LDLIBS = -l:libwayland-client.so.0 -l:libjson-c.so.5 -lm

hyprcats-bin: main.c game.h way.h
	$(CC) $(CFLAGS) main.c -o $@ $(LDLIBS)

install: hyprcats-bin
	./install.sh

clean:
	rm -f hyprcats-bin

.PHONY: install clean
