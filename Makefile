# Build grtree.exe (GR-Tree) for 16-bit MS-DOS with Open Watcom and libc16.
#   make             fetch the pinned libc16 release into build/libc16,
#                    then build grtree.exe
#   make LIBC16_ROOT=../libc16
#                    use a libc16 checkout built with its make
#   make test        host unit tests, then DOS tests under DOSBox-X
#
# grtree.exe is compiled and linked against libc16 only (its ABI is in
# libc16's docs/ABI.md), with the Open Watcom snapshot libc16 was built
# with: the libc16 tree's tools/fetch-watcom fetches it into build/tools.

LIBC16_ROOT ?= build/libc16
# A release tree, or a checkout, whose make stages the same layout in
# build/stage.
LIBC16_DIR  := $(if $(wildcard $(LIBC16_ROOT)/build/stage/VERSION),$(LIBC16_ROOT)/build/stage,$(LIBC16_ROOT))
LIBC16      := $(LIBC16_DIR)/lib/LIBC16.LIB
TOOLS_ENV   := build/tools.env
WATCOM_ENV   = . ./$(TOOLS_ENV) && PATH=$$WATCOM/binl64:$$PATH

VERSION := $(shell cat VERSION)

CC     = wcc
CFLAGS = -q -zq -zl -zld -x -ms -0 -os -s -bt=dos -wx -we \
         -I$(LIBC16_DIR)/include '-DVERSION="$(VERSION)"'

# The stack holds the path buffers of nested prompts and file operations.
STACK = 4096

HOSTCC     ?= cc
HOSTCFLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O2

SRCS = src/main.c src/screen.c src/dosx.c src/tree.c src/files.c \
       src/ops.c src/view.c src/util.c
HDRS = src/grtree.h src/util.h

OBJS = $(patsubst src/%.c,build/dos/%.obj,$(SRCS))

grtree.exe: $(OBJS) $(LIBC16) $(TOOLS_ENV)
	$(WATCOM_ENV) && wlink option quiet, nodefaultlibs, stack=$(STACK), \
	  map=build/grtree.map format dos name $@ \
	  $(foreach o,$(OBJS),file $(o)) library $(LIBC16)

build/dos/%.obj: src/%.c $(HDRS) VERSION $(LIBC16) $(TOOLS_ENV)
	@mkdir -p build/dos
	$(WATCOM_ENV) && $(CC) $(CFLAGS) -fo=$@ $<

# The pinned libc16 release (scripts/fetch-libc16). A LIBC16_ROOT given
# on the command line must already be built.
ifeq ($(LIBC16_ROOT),build/libc16)
$(LIBC16): scripts/fetch-libc16
	scripts/fetch-libc16 $(LIBC16_ROOT)
endif

# The Open Watcom snapshot libc16 names, as shell assignments.
$(TOOLS_ENV): $(LIBC16)
	mkdir -p build
	watcom=$$(sh $(LIBC16_DIR)/tools/fetch-watcom $(CURDIR)/build/tools) \
	  && printf 'WATCOM=%s\nexport WATCOM\n' "$$watcom" > $@

# Host unit tests of the code that needs no DOS (src/util.c).
build/test_util: tests/test_util.c src/util.c src/util.h
	@mkdir -p build
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ tests/test_util.c src/util.c

unit: build/test_util
	./build/test_util

dostest: grtree.exe
	sh tests/run.sh $(CURDIR)/grtree.exe

test: unit dostest

# Keeps the fetched libc16 and Open Watcom (build/libc16, build/tools).
clean:
	rm -rf *.o *.obj *.err grtree.exe \
	  $(filter-out build/libc16 build/libc16.zip build/tools,$(wildcard build/*))

.PHONY: unit dostest test clean
