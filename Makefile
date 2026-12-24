CFLAGS ?= -O2 -Wall -Wextra -std=gnu11
LDLIBS = -l:libwayland-client.so.0 -l:libjson-c.so.5 -lm
hyprcats-app: main.c game.h way.h
	$(CC) $(CFLAGS) main.c -o $@ $(LDLIBS)
test: tests.c main.c game.h way.h
	$(CC) $(CFLAGS) tests.c -o tests $(LDLIBS)
	./tests
install: hyprcats-app
	install -Dm755 hyprcats-app "$(HOME)/.local/lib/hyprcats/app"
	install -Dm755 hyprcats "$(HOME)/.local/bin/hyprcats"
clean:
	rm -f tests hyprcats-app
.PHONY: test install clean
