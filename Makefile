CC = gcc
C_FLAGS = -Wall -Wextra -fsanitize=address,undefined
C_LIBS = -lc -lssl -lcrypto
C_DEFINES = -DFW_VERSION_UINT32 -DDEBUG

LIBS = libs
SRC = src
INC = inc

SOURCES = $(addprefix $(SRC)/, main.c \
		  protocol/crc.c \
		  protocol/packet.c \
		  protocol/framer.c \
		  protocol/session.c \
		  server.c \
		  client.c \
		  connection.c \
		  app.c \
		  utils.c \
		  log.c \
		  update/request.c \
		  update/firmware.c \
		  )
INCLUDES = $(addprefix $(INC)/, protocol/crc.h \
		   protocol/packet.h \
		   protocol/packet_defs.h \
		   protocol/framer.h \
		   protocol/session.h \
		   server.h \
		   client.h \
		   connection.h \
		   app.h \
		   utils.h \
		   log.h \
		   update/request.h \
		   update/firmware.h \
		   )

INCLUDE_DIRS = $(addprefix $(INC)/, . \
			   protocol \
			   update \
			   )
INCLUDE_FLAGS = $(addprefix -I, $(INCLUDE_DIRS))

BUILD = build
TARGET = $(BUILD)/ota-server

.PHONY: all clean compile_commands run

$(TARGET): $(SOURCES) $(INCLUDES)
	mkdir -p $(BUILD)
	$(CC) $(C_FLAGS) $(C_LIBS) -ggdb $(C_DEFINES) $(INCLUDE_FLAGS) $(SOURCES) -o $@

all: clean compile_commands $(TARGET)

clean:
	rm -rf $(BUILD)
	rm -f compile_commands.json

compile_commands: clean
	bear -- $(MAKE) $(TARGET)

run: $(TARGET)
	./build/ota-server -p 8080 -c ./certs/server.crt -k ./certs/server.key -f ../ota/app/app/build/debug/app.bin -v 10 

