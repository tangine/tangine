CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -Iinclude
AR      ?= ar
PREFIX  ?= /usr/local

SRC  := $(wildcard src/*.c)
OBJ  := $(SRC:.c=.o)
TSRC := $(wildcard tests/*.c)

.PHONY: build test example clean install

build: libtoulmin.a

$(OBJ): include/toulmin/toulmin.h src/internal.h

libtoulmin.a: $(OBJ)
	$(AR) rcs $@ $^

test: libtoulmin.a
	@mkdir -p build
	$(CC) $(CFLAGS) $(TSRC) libtoulmin.a -lm -o build/test_toulmin
	./build/test_toulmin

# quickstart 예제 빌드·실행 (README quick start 원본이 실제로 컴파일되는지 확인)
example: libtoulmin.a
	@mkdir -p build
	$(CC) $(CFLAGS) examples/quickstart.c libtoulmin.a -lm -o build/quickstart
	./build/quickstart

install: libtoulmin.a
	install -d $(DESTDIR)$(PREFIX)/lib $(DESTDIR)$(PREFIX)/include/toulmin
	install -m 644 libtoulmin.a $(DESTDIR)$(PREFIX)/lib/
	install -m 644 include/toulmin/toulmin.h $(DESTDIR)$(PREFIX)/include/toulmin/
	install -d $(DESTDIR)$(PREFIX)/lib/pkgconfig
	sed "s|@PREFIX@|$(PREFIX)|" toulmin.pc.in > $(DESTDIR)$(PREFIX)/lib/pkgconfig/toulmin.pc

clean:
	rm -rf $(OBJ) libtoulmin.a build
