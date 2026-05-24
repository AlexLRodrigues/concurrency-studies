CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g
LDFLAGS = -pthread

TARGET = mutex

.PHONY: all run clean

all: $(TARGET)

$(TARGET): mutex.c
	$(CC) $(CFLAGS) -o $(TARGET) mutex.c $(LDFLAGS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
