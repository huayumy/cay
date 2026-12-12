CC ?= cc
PKG_CONFIG ?= pkg-config

CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -std=c11
CPPFLAGS += -D_GNU_SOURCE $(shell $(PKG_CONFIG) --cflags libcurl libgit2 2>/dev/null)
LDLIBS += $(shell $(PKG_CONFIG) --libs libcurl libgit2 2>/dev/null || echo -lcurl -lgit2) -lm

SRC = cay.c aur.c rpc.c json.c git.c makepkg.c util.c
OBJ = $(SRC:.c=.o)

all: cay

cay: $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

%.o: %.c cay.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

install: cay
	install -d $(DESTDIR)/opt/cay
	install -m755 cay $(DESTDIR)/opt/cay/cay

test: cay
	sh tests/run.sh

clean:
	rm -f cay $(OBJ)

.PHONY: all install test clean
