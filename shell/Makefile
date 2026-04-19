CC = gcc
CFLAGS = -Wall -Iinclude -g
SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)
TARGET = shell.out

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f src/*.o $(TARGET)
