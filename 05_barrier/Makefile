CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g
LDFLAGS = -pthread -lm

TARGET = barrier

.PHONY: all run clean

all: $(TARGET)

$(TARGET): barrier.c
	$(CC) $(CFLAGS) -o $(TARGET) barrier.c $(LDFLAGS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
