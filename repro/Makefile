# SPDX-License-Identifier: GPL-3.0-or-later
#
# make        builds both programs
# make run    builds and runs them, which is the output the reports quote
# make clean  removes them

CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic

PROGRAMS = fifo-hang symlink-trunc

all: $(PROGRAMS)

fifo-hang: fifo-hang.c
	$(CC) $(CFLAGS) -o $@ $<

symlink-trunc: symlink-trunc.c
	$(CC) $(CFLAGS) -o $@ $<

run: all
	@echo "== fifo-hang =="
	@./fifo-hang
	@echo
	@echo "== symlink-trunc =="
	@./symlink-trunc

clean:
	rm -f $(PROGRAMS)

.PHONY: all run clean
