CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra
CFLAGS  += -std=c11
PREFIX  ?= /usr/local

PROGS = g1010 canon-maint testpage ppd-tool profile-tool
ifeq ($(shell uname -s),Linux)
PROGS += usbreset
endif

all: $(PROGS)

g1010 canon-maint testpage usbreset: %: src/%.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

ppd-tool: src/ppd-tool.c src/util.c src/json.c src/util.h src/json.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) -lm

profile-tool: src/profile-tool.c src/util.c src/json.c src/util.h src/json.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) -lm

install: all
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(PROGS) $(DESTDIR)$(PREFIX)/bin

clean:
	rm -f $(PROGS) usbreset

.PHONY: all install clean
