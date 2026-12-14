CC      ?= clang
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter
SRCDIR   = src
INCDIR   = include
BUILDDIR = build
RUNTIME  = runtime
BIN      = ../cln

SRCS = $(wildcard $(SRCDIR)/*.c)
OBJS = $(patsubst $(SRCDIR)/%.c,$(BUILDDIR)/%.o,$(SRCS))
RT_OBJ = $(RUNTIME)/cmltn_runtime.o

.PHONY: all runtime clean

all: runtime $(BIN)

runtime: $(RT_OBJ)

$(RT_OBJ): $(RUNTIME)/cmltn_runtime.c
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -I$(INCDIR) -c $< -o $@

$(BIN): $(OBJS) $(RT_OBJ)
	$(CC) $(CFLAGS) $(OBJS) -o $(BIN)

clean:
	rm -rf $(BUILDDIR)
	rm -f $(RT_OBJ)
	rm -f $(BIN)
