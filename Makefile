CFLAGS ?= -O2 -Wall -Wextra -std=gnu11
LDLIBS = -l:libwayland-client.so.0 -l:libjson-c.so.5 -l:libpng16.so.16 -lm
CORE = game.c animation.c character.c config.c
HEADERS = game.h animation.h character.h config.h

hyprcats-bin: main.c way.h $(CORE) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) main.c $(CORE) -o $@ $(LDLIBS)

install: hyprcats-bin
	./install.sh

clean:
	rm -f hyprcats-bin hyprcats-tests

.PHONY: install clean
