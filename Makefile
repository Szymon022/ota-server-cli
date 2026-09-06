CC = gcc
C_FLAGS = -Wall -Wextra -fsanitize=address,undefined
C_LIBS =
C_DEFINES =

LIBS = libs
SRC = src
INC = inc

SOURCES = main.c
INCLUDES =

BUILD = build
TARGET = $(BUILD)/ota-server

.PHONY: all clean

all: clean $(TARGET) run compile_commands

run: $(TARGET)
	./$(TARGET)

$(TARGET): $(SRC)/$(SOURCES) $(INC)/$(INCLUDES)
	mkdir -p $(BUILD)
	$(CC) $(C_FLAGS) $(C_LIBS) $(C_DEFINES) $(SRC)/$(SOURCES) -o $@

clean:
	rm -rf $(BUILD)
	rm -f compile_commands.json

compile_commands: clean
	bear -- $(MAKE) $(TARGET)




