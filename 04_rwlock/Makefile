CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g
LDFLAGS = -pthread

TARGET = rwlock

.PHONY: all run clean

all: $(TARGET)

$(TARGET): rwlock.c
	$(CC) $(CFLAGS) -o $(TARGET) rwlock.c $(LDFLAGS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
