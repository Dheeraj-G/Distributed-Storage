# Makefile for Distributed Storage System (C version)

# Detect compiler
CC ?= $(shell [ -f /Library/Developer/CommandLineTools/usr/bin/clang ] && echo /Library/Developer/CommandLineTools/usr/bin/clang || which clang || echo gcc)

# Get SDK path for macOS - try multiple locations
SDK_PATH := $(shell xcrun --show-sdk-path 2>/dev/null)
ifeq ($(SDK_PATH),)
    # Try to find SDK in common locations
    SDK_PATH := $(shell ls -d /Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk 2>/dev/null | head -1)
endif

# Use SDK if it exists
ifneq ($(wildcard $(SDK_PATH)),)
    SDK_FLAGS = -isysroot $(SDK_PATH)
endif

CFLAGS = -std=c11 -Wall -Wextra -O2 -pthread $(SDK_FLAGS)
INCLUDES = -I.

# Source files
TCP_HELPERS_SRC = utils/tcp_helpers.c
CLIENT_LIB_SRC = client/client_lib.c
DATA_SERVER_SRC = data_server/data_server.c
METADATA_SERVER_SRC = metadata_server/metadata_server.c
DEMO_SRC = demo.c
TEST_SRC = tests/test_write_read.c

# Object files
TCP_HELPERS_OBJ = $(TCP_HELPERS_SRC:.c=.o)
CLIENT_LIB_OBJ = $(CLIENT_LIB_SRC:.c=.o)

# Create bin directory for executables
BIN_DIR = bin

# Targets
all: $(BIN_DIR) metadata_server data_server demo test_write_read

$(BIN_DIR):
	@mkdir -p $(BIN_DIR)

# TCP helpers object
utils/tcp_helpers.o: utils/tcp_helpers.c utils/tcp_helpers.h
	$(CC) $(CFLAGS) $(INCLUDES) -c utils/tcp_helpers.c -o utils/tcp_helpers.o

# Client library object
client/client_lib.o: client/client_lib.c client/client_lib.h utils/tcp_helpers.h
	$(CC) $(CFLAGS) $(INCLUDES) -c client/client_lib.c -o client/client_lib.o

# Data server
data_server: $(BIN_DIR) data_server/data_server.c utils/tcp_helpers.o
	$(CC) $(CFLAGS) $(INCLUDES) data_server/data_server.c utils/tcp_helpers.o -o $(BIN_DIR)/data_server

# Metadata server  
metadata_server: $(BIN_DIR) metadata_server/metadata_server.c utils/tcp_helpers.o
	$(CC) $(CFLAGS) $(INCLUDES) metadata_server/metadata_server.c utils/tcp_helpers.o -o $(BIN_DIR)/metadata_server

# Demo
demo: $(BIN_DIR) demo.c client/client_lib.o utils/tcp_helpers.o
	$(CC) $(CFLAGS) $(INCLUDES) demo.c client/client_lib.o utils/tcp_helpers.o -o $(BIN_DIR)/demo

# Test
test_write_read: $(BIN_DIR) tests/test_write_read.c client/client_lib.o utils/tcp_helpers.o
	$(CC) $(CFLAGS) $(INCLUDES) tests/test_write_read.c client/client_lib.o utils/tcp_helpers.o -o $(BIN_DIR)/test_write_read

# Clean
clean:
	rm -f *.o utils/*.o client/*.o
	rm -rf $(BIN_DIR)
	rm -f metadata.json

# Phony targets
.PHONY: all clean
