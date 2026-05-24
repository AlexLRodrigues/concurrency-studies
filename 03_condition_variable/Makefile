CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -g
LDFLAGS = -pthread

TARGET = condition_variable

.PHONY: all run clean

all: $(TARGET)

$(TARGET): condition_variable.c
	$(CC) $(CFLAGS) -o $(TARGET) condition_variable.c $(LDFLAGS)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
