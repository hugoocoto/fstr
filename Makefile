CFLAGS = -Wall -Wextra -ggdb

all: main test

main: main.c fstr.h
	gcc $(CFLAGS) -o main main.c

test: test.c fstr.h
	gcc $(CFLAGS) -UNDEBUG -o test test.c

check: test
	./test
