# Distributed Storage System

A mini distributed storage system inspired by Google Colossus, implemented in C.

## Project Structure

```
distributed_storage/
├── client/              # Client library
│   ├── client_lib.h
│   └── client_lib.c
├── metadata_server/     # Metadata server
│   └── metadata_server.c
├── data_server/         # Data server
│   └── data_server.c
├── utils/               # TCP utilities
│   ├── tcp_helpers.h
│   └── tcp_helpers.c
├── tests/               # Test files
│   └── test_write_read.c
├── demo.c               # Demo application
└── CMakeLists.txt       # Build configuration
```

## Features

### Client Library
- **APIs**: `create_file(path)`, `write(file_handle, offset, data)`, `read(file_handle, offset, length)`
- Connects to metadata server and data servers over TCP
- Handles splitting files into fixed-size chunks (1 MB)
- Supports basic metadata caching to reduce TCP requests
- Handles retries if a data server is unavailable

### Metadata Server
- Listens on a TCP port and handles requests from clients
- Stores metadata persistently in a JSON file
- Maps: `file path -> list of chunk IDs -> data server locations`
- Handles chunk allocation and mapping chunks to data servers
- Simple file locking for concurrent writes

### Data Server
- Listens on a TCP port and stores chunks of data
- Supports `WRITE_CHUNK(chunk_id, data)` and `READ_CHUNK(chunk_id)` commands
- Sends ACKs for writes and requested data for reads

## Building

### Prerequisites
- C11 compiler (gcc or clang)
- pthread support (usually included with compiler)
- Make

### Build Steps

**Option 1: Using Makefile (Recommended)**
```bash
cd distributed_storage
make
```

**Option 2: Using CMake (if installed)**
```bash
cd distributed_storage
mkdir build
cd build
cmake ..
make
```

This will create executables in the `bin/` directory:
- `bin/metadata_server` - Metadata server executable
- `bin/data_server` - Data server executable
- `bin/demo` - Demo application
- `bin/test_write_read` - Test executable

## Running

### Option 1: Run the Demo

The demo automatically starts all servers and tests the system:

```bash
./bin/demo
```

### Option 2: Run Servers Manually

1. Start metadata server:
```bash
./bin/metadata_server 8080 127.0.0.1:8081 127.0.0.1:8082
```

2. Start data servers (in separate terminals):
```bash
./bin/data_server 8081
./bin/data_server 8082
```

3. Use the client library in your own application or run tests.

## Usage Example

```c
#include "client/client_lib.h"

// Create client
Client* client = client_create("127.0.0.1", 8080);

// Create a file
FileHandle* handle = client_create_file(client, "/myfile.txt");

// Write data
const char* data = "Hello, World!";
client_write(client, handle, 0, data, strlen(data));

// Read data
size_t read_len;
char* read_data = client_read(client, handle, 0, strlen(data), &read_len);

// Cleanup
free(read_data);
client_close_file(handle);
client_destroy(client);
```

## Protocol

### Client to Metadata Server
- `CREATE_FILE <file_path>` - Create a new file
- `GET_CHUNK_LOCATIONS <file_path>` - Get chunk locations for a file
- `ALLOCATE_CHUNKS <file_path> <num_chunks>` - Allocate new chunks

### Client to Data Server
- `WRITE_CHUNK <chunk_id> <data>` - Write chunk data
- `READ_CHUNK <chunk_id>` - Read chunk data

### Responses
- `OK <message>` - Success
- `ACK <chunk_id>` - Write acknowledged
- `DATA <chunk_id> <data>` - Chunk data
- `ERROR <message>` - Error occurred

## Notes

- Chunks are stored on disk in the `chunks/` directory (data servers). Each chunk is stored as a file named after its chunk ID.
- Metadata is persisted to `metadata.json` in the current directory.
- The system supports concurrent reads and writes with basic file locking.
- Chunk size is fixed at 1 MB.

## License

This is a demonstration project for educational purposes.

