# Build grtree.exe (GR-Tree) for 16-bit MS-DOS with Open Watcom and libc16.
#   make             fetch the pinned libc16 release into build/libc16,
#                    then build grtree.exe
#   make LIBC16_ROOT=../libc16
#                    use a libc16 checkout built with its make
#   make test        host unit tests, the DOS tests under DOSBox-X, and
#                    the tests on a GR-DOS kernel under QEMU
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
       src/ops.c src/view.c src/util.c src/cache.c \
       src/edit.c
HDRS = src/grtree.h src/util.h

OBJS = $(patsubst src/%.c,build/dos/%.obj,$(SRCS))

# The test build: grtree.exe with fault injection (src/dosx.c), which
# the tests use to make DOS calls fail. It is not released.
FOBJS = $(patsubst src/%.c,build/fault/%.obj,$(SRCS))
FAULT = build/grtreef.exe
# Runs a program with little memory free, for the tests.
HOG   = build/hog.exe

grtree.exe: $(OBJS) $(LIBC16) $(TOOLS_ENV)
	$(WATCOM_ENV) && wlink option quiet, nodefaultlibs, stack=$(STACK), \
	  map=build/grtree.map format dos name $@ \
	  $(foreach o,$(OBJS),file $(o)) library $(LIBC16)

build/dos/%.obj: src/%.c $(HDRS) VERSION $(LIBC16) $(TOOLS_ENV)
	@mkdir -p build/dos
	$(WATCOM_ENV) && $(CC) $(CFLAGS) -fo=$@ $<

$(FAULT): $(FOBJS) $(LIBC16) $(TOOLS_ENV)
	$(WATCOM_ENV) && wlink option quiet, nodefaultlibs, stack=$(STACK) \
	  format dos name $@ \
	  $(foreach o,$(FOBJS),file $(o)) library $(LIBC16)

build/fault/%.obj: src/%.c $(HDRS) VERSION $(LIBC16) $(TOOLS_ENV)
	@mkdir -p build/fault
	$(WATCOM_ENV) && $(CC) $(CFLAGS) -DFAULTS -fo=$@ $<

$(HOG): tests/hog.c $(LIBC16) $(TOOLS_ENV)
	@mkdir -p build/dos
	$(WATCOM_ENV) && $(CC) $(CFLAGS) -fo=build/dos/hog.obj tests/hog.c \
	  && wlink option quiet, nodefaultlibs, stack=1024 format dos name $@ \
	  file build/dos/hog.obj library $(LIBC16)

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

dostest: grtree.exe $(FAULT) $(HOG)
	sh tests/run.sh $(CURDIR)/grtree.exe $(CURDIR)/$(FAULT) $(CURDIR)/$(HOG)

# On a real DOS kernel: the pinned GR-DOS release (scripts/fetch-grdos),
# booted in QEMU, for what DOSBox-X's own DOS does not have: SUBST.
build/grdos.img: scripts/fetch-grdos
	scripts/fetch-grdos $@

grdostest: grtree.exe build/grdos.img
	sh tests/grdos.sh $(CURDIR)/grtree.exe $(CURDIR)/build/grdos.img

test: unit dostest grdostest

# Keeps the fetched libc16 and Open Watcom (build/libc16, build/tools).
clean:
	rm -rf *.o *.obj *.err grtree.exe \
	  $(filter-out build/libc16 build/libc16.zip build/tools build/grdos.img,$(wildcard build/*))

.PHONY: unit dostest grdostest test clean
