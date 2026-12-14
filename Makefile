CC      ?= clang
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter
VERSION := $(shell cat $(CURDIR)/VERSION 2>/dev/null || echo 0.0.0)
CFLAGS  += -DCMLTN_VERSION=\"$(VERSION)\"
SRCDIR   = bootstrap/src
INCDIR   = bootstrap/include
BUILDDIR = bootstrap/build
RUNTIME  = bootstrap/runtime
BIN      = cln

SRCS = $(wildcard $(SRCDIR)/*.c)
OBJS = $(patsubst $(SRCDIR)/%.c,$(BUILDDIR)/%.o,$(SRCS))
RT_OBJ = $(RUNTIME)/cmltn_runtime.o
CORE_SRCS = $(wildcard $(RUNTIME)/*_core.c) $(RUNTIME)/gfx_renderer_vulkan.c
CORE_OBJS = $(patsubst $(RUNTIME)/%.c,$(BUILDDIR)/%.o,$(CORE_SRCS))
OBJS += $(CORE_OBJS)
.PHONY: all runtime clean test install

all: runtime $(BIN)

runtime: $(RT_OBJ)

$(RT_OBJ): $(RUNTIME)/cmltn_runtime.c
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -I$(INCDIR) -c $< -o $@

$(BUILDDIR)/%.o: $(RUNTIME)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -I$(INCDIR) -c $< -o $@

$(BIN): $(OBJS) $(RT_OBJ)
	$(CC) $(CFLAGS) $(OBJS) -o $(BIN) -lm -lpng -ljpeg -lz

test: all
	@bash tests/run_tests.sh

clean:
	rm -rf $(BUILDDIR)
	rm -f $(RT_OBJ)
	rm -f $(BIN)

install: all
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)
