# Host unit tests for the pure-C core (no Flipper needed): make test
# The app itself is built with uFBT: make fap
CC ?= gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
CORE = core/marauder.c core/signal.c core/watch.c core/classify.c core/makers_gen.c core/guard.c core/found.c
TESTS = marauder signal watch classify guard found
UFBT = UFBT_HOME=$(CURDIR)/.ufbt .venv/bin/ufbt

.PHONY: test fap lint clean check
test: $(TESTS:%=tests/bin/test_%)
	@set -e; for t in $^; do ./$$t; done

tests/bin/test_%: tests/test_%.c $(CORE) core/*.h tests/t.h
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) -o $@ $< $(CORE) -lm

fap:
	$(UFBT) build
	@mkdir -p dist && cp .ufbt/build/wifi_hunter.fap dist/

lint:
	$(UFBT) lint

clean:
	rm -rf tests/bin dist build

# Everything that must pass before a release
check: test lint fap
