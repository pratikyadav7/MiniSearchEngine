# Makefile (updated to include search.c)
CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -g

OBJS = main.o indexer.o search.o

all: mini_search

mini_search: $(OBJS)
	$(CC) $(CFLAGS) -o mini_search $(OBJS)

main.o: main.c indexer.h search.h
	$(CC) $(CFLAGS) -c main.c

indexer.o: indexer.c indexer.h
	$(CC) $(CFLAGS) -c indexer.c

search.o: search.c search.h indexer.h
	$(CC) $(CFLAGS) -c search.c

clean:
	rm -f $(OBJS) mini_search
