#ifndef CLIENT_LIB_H
#define CLIENT_LIB_H

#include <stddef.h>
#include <stdbool.h>

// Chunk entry: chunk_id -> server
typedef struct ChunkEntry {
    char* chunk_id;
    char* server;
    struct ChunkEntry* next;
} ChunkEntry;

// Chunk list
typedef struct {
    ChunkEntry* head;
    ChunkEntry* tail;
    size_t count;
} ChunkList;

// File handle structure
typedef struct {
    char* file_path;
    ChunkList chunks;
} FileHandle;

// Metadata cache entry
typedef struct CacheEntry {
    char* file_path;
    ChunkList chunks;
    struct CacheEntry* next;
} CacheEntry;

// Client structure for distributed storage
typedef struct {
    char* metadata_host;
    int metadata_port;
    int metadata_socket;
    CacheEntry* metadata_cache;
    size_t chunk_size;  // Chunk size (50 bytes for testing)
} Client;

// Initialize client with metadata server address
Client* client_create(const char* metadata_server_host, int metadata_server_port);

// Cleanup client
void client_destroy(Client* client);

// Create a new file
FileHandle* client_create_file(Client* client, const char* file_path);

// Write data to file at offset
bool client_write(Client* client, FileHandle* handle, size_t offset, const char* data, size_t data_len);

// Read data from file at offset
// Returns allocated string (caller must free) or NULL on error
char* client_read(Client* client, FileHandle* handle, size_t offset, size_t length, size_t* out_length);

// Close file handle
void client_close_file(FileHandle* handle);

#endif // CLIENT_LIB_H
