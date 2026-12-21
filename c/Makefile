CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -Iinclude
AR      ?= ar
PREFIX  ?= /usr/local

SRC  := $(wildcard src/*.c)
OBJ  := $(SRC:.c=.o)
TSRC := $(wildcard tests/*.c)

.PHONY: build test example clean install

build: libtangine.a

$(OBJ): include/tangine/tangine.h src/internal.h

libtangine.a: $(OBJ)
	$(AR) rcs $@ $^

test: libtangine.a
	@mkdir -p build
	$(CC) $(CFLAGS) $(TSRC) libtangine.a -lm -o build/test_tangine
	./build/test_tangine

# quickstart 예제 빌드·실행 (README quick start 원본이 실제로 컴파일되는지 확인)
example: libtangine.a
	@mkdir -p build
	$(CC) $(CFLAGS) examples/quickstart.c libtangine.a -lm -o build/quickstart
	./build/quickstart

install: libtangine.a
	install -d $(DESTDIR)$(PREFIX)/lib $(DESTDIR)$(PREFIX)/include/tangine
	install -m 644 libtangine.a $(DESTDIR)$(PREFIX)/lib/
	install -m 644 include/tangine/tangine.h $(DESTDIR)$(PREFIX)/include/tangine/
	install -d $(DESTDIR)$(PREFIX)/lib/pkgconfig
	sed "s|@PREFIX@|$(PREFIX)|" tangine.pc.in > $(DESTDIR)$(PREFIX)/lib/pkgconfig/tangine.pc

clean:
	rm -rf $(OBJ) libtangine.a build
