CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g
LDFLAGS = -pthread

TARGET = semaphore

.PHONY: all run clean

all: $(TARGET)

$(TARGET): semaphore.c
	$(CC) $(CFLAGS) -o $(TARGET) semaphore.c $(LDFLAGS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
