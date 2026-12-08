# leancc -- a content-addressed compiler cache for Lean 4
# SPDX-License-Identifier: Apache-2.0 OR MIT

CC      ?= cc
CFLAGS  ?= -O3
WARN    := -std=c11 -Wall -Wextra -Wshadow -Wstrict-prototypes -Wmissing-prototypes -pthread
PREFIX  ?= /usr/local
BINDIR  ?= $(PREFIX)/bin
JOBS    ?= 8

SRCS := src/main.c src/wrap.c src/store.c src/toolchain.c src/sha256.c src/util.c
OBJS := $(SRCS:src/%.c=build/%.o)
HDRS := src/leancc.h

.PHONY: all test check install uninstall clean

# Translation units are compiled in parallel even under a plain `make`.
all:
	@$(MAKE) --no-print-directory -j$(JOBS) bin/leancc

build/%.o: src/%.c $(HDRS) Makefile
	@mkdir -p build
	$(CC) $(CFLAGS) $(WARN) $(CPPFLAGS) -c -o $@ $<

bin/leancc: $(OBJS)
	@mkdir -p bin
	$(CC) $(CFLAGS) -pthread $(LDFLAGS) -o $@ $(OBJS)

test: all
	./bin/leancc selftest
	./tests/run_tests.sh

check: test

install: all
	install -d $(DESTDIR)$(BINDIR)
	install -m 0755 bin/leancc $(DESTDIR)$(BINDIR)/leancc

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/leancc

clean:
	rm -rf bin build
