#include "client_lib.h"
#include "../utils/tcp_helpers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>

#define CHUNK_SIZE 50  // 50 bytes (small for testing)
#define DRIVE_ONE "drive_one"
#define DRIVE_TWO "drive_two"

// Determine which drive to use for a chunk (round-robin based on chunk_id hash)
static const char* select_drive(const char* chunk_id) {
    // Simple hash of chunk_id to determine drive
    unsigned int hash = 0;
    for (const char* p = chunk_id; *p; p++) {
        hash = hash * 31 + (unsigned char)*p;
    }
    return (hash % 2 == 0) ? DRIVE_ONE : DRIVE_TWO;
}

// Helper: duplicate string
static char* strdup_safe(const char* s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char* copy = (char*)malloc(len + 1);
    if (copy) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

// Helper: find substring
static const char* str_find(const char* haystack, const char* needle) {
    return strstr(haystack, needle);
}

// Helper: parse JSON chunk array (simple parser for {"chunks": [{"chunk_id": "...", "server": "..."}, ...]})
static int parse_chunks_json(const char* json_str, ChunkList* chunks) {
    chunks->head = NULL;
    chunks->tail = NULL;
    chunks->count = 0;
    
    // Find "chunks" array
    const char* chunks_start = str_find(json_str, "\"chunks\"");
    if (!chunks_start) return 0;
    
    chunks_start = str_find(chunks_start, "[");
    if (!chunks_start) return 0;
    chunks_start++;
    
    // Parse each chunk object
    while (*chunks_start && *chunks_start != ']') {
        // Skip whitespace
        while (*chunks_start == ' ' || *chunks_start == '\n' || *chunks_start == '\t') chunks_start++;
        if (*chunks_start == ']') break;
        if (*chunks_start != '{') {
            chunks_start++;
            continue;
        }
        
        // Find chunk_id value
        const char* chunk_id_key = str_find(chunks_start, "\"chunk_id\"");
        if (!chunk_id_key) break;
        // Skip past the key to find the colon
        const char* colon = strchr(chunk_id_key + 10, ':');
        if (!colon) break;
        // Skip colon and whitespace
        const char* chunk_id_start = colon + 1;
        while (*chunk_id_start == ' ' || *chunk_id_start == '\t') chunk_id_start++;
        // Find opening quote of value
        if (*chunk_id_start != '"') break;
        chunk_id_start++;
        const char* chunk_id_end = strchr(chunk_id_start, '"');
        if (!chunk_id_end) break;
        
        // Find server value
        const char* server_key = str_find(chunk_id_end, "\"server\"");
        if (!server_key) break;
        // Skip past the key to find the colon
        colon = strchr(server_key + 8, ':');
        if (!colon) break;
        // Skip colon and whitespace
        const char* server_start = colon + 1;
        while (*server_start == ' ' || *server_start == '\t') server_start++;
        // Find opening quote of value
        if (*server_start != '"') break;
        server_start++;
        const char* server_end = strchr(server_start, '"');
        if (!server_end) break;
        
        // Extract values
        size_t chunk_id_len = chunk_id_end - chunk_id_start;
        size_t server_len = server_end - server_start;
        
        ChunkEntry* entry = (ChunkEntry*)malloc(sizeof(ChunkEntry));
        entry->chunk_id = (char*)malloc(chunk_id_len + 1);
        entry->server = (char*)malloc(server_len + 1);
        memcpy(entry->chunk_id, chunk_id_start, chunk_id_len);
        entry->chunk_id[chunk_id_len] = '\0';
        memcpy(entry->server, server_start, server_len);
        entry->server[server_len] = '\0';
        entry->next = NULL;
        
        if (chunks->head == NULL) {
            chunks->head = entry;
            chunks->tail = entry;
        } else {
            chunks->tail->next = entry;
            chunks->tail = entry;
        }
        chunks->count++;
        
        // Move to next object
        chunks_start = str_find(server_end, "}");
        if (!chunks_start) break;
        chunks_start++;
    }
    
    return chunks->count;
}

// Helper: free chunk list
static void chunk_list_free(ChunkList* list) {
    ChunkEntry* entry = list->head;
    while (entry) {
        ChunkEntry* next = entry->next;
        free(entry->chunk_id);
        free(entry->server);
        free(entry);
        entry = next;
    }
    list->head = NULL;
    list->tail = NULL;
    list->count = 0;
}

// Helper: copy chunk list
static void chunk_list_copy(ChunkList* dest, const ChunkList* src) {
    chunk_list_free(dest);
    ChunkEntry* entry = src->head;
    while (entry) {
        ChunkEntry* new_entry = (ChunkEntry*)malloc(sizeof(ChunkEntry));
        new_entry->chunk_id = strdup_safe(entry->chunk_id);
        new_entry->server = strdup_safe(entry->server);
        new_entry->next = NULL;
        
        if (dest->head == NULL) {
            dest->head = new_entry;
            dest->tail = new_entry;
        } else {
            dest->tail->next = new_entry;
            dest->tail = new_entry;
        }
        dest->count++;
        
        entry = entry->next;
    }
}

// Helper: append chunk to list
static void chunk_list_append(ChunkList* list, const char* chunk_id, const char* server) {
    ChunkEntry* entry = (ChunkEntry*)malloc(sizeof(ChunkEntry));
    entry->chunk_id = strdup_safe(chunk_id);
    entry->server = strdup_safe(server);
    entry->next = NULL;
    
    if (list->head == NULL) {
        list->head = entry;
        list->tail = entry;
    } else {
        list->tail->next = entry;
        list->tail = entry;
    }
    list->count++;
}

// Helper: get chunk at index
static ChunkEntry* chunk_list_get(ChunkList* list, size_t index) {
    ChunkEntry* entry = list->head;
    size_t i = 0;
    while (entry && i < index) {
        entry = entry->next;
        i++;
    }
    return entry;
}

// Helper: find cache entry
static CacheEntry* cache_find(Client* client, const char* file_path) {
    CacheEntry* entry = client->metadata_cache;
    while (entry) {
        if (strcmp(entry->file_path, file_path) == 0) {
            return entry;
        }
        entry = entry->next;
    }
    return NULL;
}

// Helper: get or create cache entry
static CacheEntry* cache_get_or_create(Client* client, const char* file_path) {
    CacheEntry* entry = cache_find(client, file_path);
    if (entry) return entry;
    
    entry = (CacheEntry*)malloc(sizeof(CacheEntry));
    entry->file_path = strdup_safe(file_path);
    entry->chunks.head = NULL;
    entry->chunks.tail = NULL;
    entry->chunks.count = 0;
    entry->next = client->metadata_cache;
    client->metadata_cache = entry;
    return entry;
}

// Parse server address (host:port)
static int parse_server_address(const char* server, char** host, int* port) {
    const char* colon = strchr(server, ':');
    if (!colon) {
        *host = NULL;
        *port = 0;
        return 0;
    }
    
    size_t host_len = colon - server;
    *host = (char*)malloc(host_len + 1);
    memcpy(*host, server, host_len);
    (*host)[host_len] = '\0';
    
    *port = atoi(colon + 1);
    return 1;
}

// Connect to metadata server
static int client_connect_to_metadata_server(Client* client) {
    client->metadata_socket = tcp_connect_to_server(client->metadata_host, client->metadata_port);
    return client->metadata_socket >= 0;
}

// Disconnect from metadata server
static void client_disconnect_from_metadata_server(Client* client) {
    if (client->metadata_socket >= 0) {
        tcp_close_socket(client->metadata_socket);
        client->metadata_socket = -1;
    }
}

// Get chunk locations
static int client_get_chunk_locations(Client* client, const char* file_path, ChunkList* chunks) {
    CacheEntry* cache_entry = cache_find(client, file_path);
    if (cache_entry) {
        chunk_list_copy(chunks, &cache_entry->chunks);
        return 1;
    }
    
    if (client->metadata_socket < 0) {
        client_connect_to_metadata_server(client);
    }
    
    char request[1024];
    snprintf(request, sizeof(request), "GET_CHUNK_LOCATIONS %s", file_path);
    tcp_send_data(client->metadata_socket, request, strlen(request));
    
    size_t response_len;
    char* response = tcp_receive_data(client->metadata_socket, 1024 * 1024, &response_len);
    
    parse_chunks_json(response, chunks);
    
    CacheEntry* new_cache_entry = cache_get_or_create(client, file_path);
    chunk_list_copy(&new_cache_entry->chunks, chunks);
    
    free(response);
    return 1;
}

// Allocate chunks
static int client_allocate_chunks(Client* client, const char* file_path, size_t num_chunks, ChunkList* new_chunks) {
    printf("\n=== CLIENT: ALLOCATING CHUNKS ===\n");
    printf("File: %s\n", file_path);
    printf("Number of chunks: %zu\n", num_chunks);
    printf("==================================\n\n");
    
    if (client->metadata_socket < 0) {
        client_connect_to_metadata_server(client);
    }
    
    char request[1024];
    snprintf(request, sizeof(request), "ALLOCATE_CHUNKS %s %zu", file_path, num_chunks);
    tcp_send_data(client->metadata_socket, request, strlen(request));
    
    size_t response_len;
    char* response = tcp_receive_data(client->metadata_socket, 1024 * 1024, &response_len);
    
    parse_chunks_json(response, new_chunks);
    
    printf("\n=== CLIENT: CHUNKS ALLOCATED ===\n");
    ChunkEntry* entry = new_chunks->head;
    size_t idx = 0;
    while (entry) {
        printf("Chunk %zu: ID=%s, Server=%s\n", idx++, entry->chunk_id, entry->server);
        entry = entry->next;
    }
    printf("=================================\n\n");
    
    CacheEntry* cache_entry = cache_get_or_create(client, file_path);
    entry = new_chunks->head;
    while (entry) {
        chunk_list_append(&cache_entry->chunks, entry->chunk_id, entry->server);
        entry = entry->next;
    }
    
    free(response);
    return 1;
}

// Write chunk to server
static int client_write_chunk_to_server(const char* server, const char* chunk_id, const char* data, size_t data_len) {
    char* host;
    int port;
    parse_server_address(server, &host, &port);
    
    // Determine which drive to use
    const char* drive = select_drive(chunk_id);
    
    int socket_fd = tcp_connect_to_server(host, port);
    
    // Format: "WRITE_CHUNK <chunk_id> <drive> <data>"
    size_t request_len = strlen("WRITE_CHUNK ") + strlen(chunk_id) + 1 + strlen(drive) + 1 + data_len;
    char* request = (char*)malloc(request_len + 1);
    snprintf(request, request_len + 1, "WRITE_CHUNK %s %s ", chunk_id, drive);
    memcpy(request + strlen(request), data, data_len);
    request[request_len] = '\0';
    
    tcp_send_data(socket_fd, request, request_len);
    free(request);
    
    size_t response_len;
    char* response = tcp_receive_data(socket_fd, 1024 * 1024, &response_len);
    tcp_close_socket(socket_fd);
    
    if (!response) {
        fprintf(stderr, "Error: No response from server %s for chunk %s\n", server, chunk_id);
        free(host);
        return 0;
    }
    
    // Check if we got an ACK
    if (strncmp(response, "ACK", 3) == 0) {
        // Success
        free(response);
        free(host);
        return 1;
    } else if (strncmp(response, "ERROR", 5) == 0) {
        fprintf(stderr, "Error from server %s for chunk %s: %s\n", server, chunk_id, response);
        free(response);
        free(host);
        return 0;
    } else {
        fprintf(stderr, "Unexpected response from server %s for chunk %s: %s\n", server, chunk_id, response);
        free(response);
        free(host);
        return 0;
    }
}

// Read chunk from server
static char* client_read_chunk_from_server(const char* server, const char* chunk_id, size_t* out_len) {
    char* host;
    int port;
    parse_server_address(server, &host, &port);
    
    // Determine which drive to use
    const char* drive = select_drive(chunk_id);
    
    int socket_fd = tcp_connect_to_server(host, port);
    
    // Format: "READ_CHUNK <chunk_id> <drive>"
    char request[1024];
    snprintf(request, sizeof(request), "READ_CHUNK %s %s", chunk_id, drive);
    tcp_send_data(socket_fd, request, strlen(request));
    
    size_t response_len;
    char* response = tcp_receive_data(socket_fd, 2 * 1024 * 1024, &response_len);
    tcp_close_socket(socket_fd);
    
    char* result = NULL;
    if (response && strncmp(response, "DATA", 4) == 0) {
        char* first_space = strchr(response, ' ');
        char* second_space = strchr(first_space + 1, ' ');
        size_t data_len = response_len - (second_space + 1 - response);
        result = (char*)malloc(data_len + 1);
        memcpy(result, second_space + 1, data_len);
        result[data_len] = '\0';
        if (out_len) *out_len = data_len;
    }
    
    free(response);
    free(host);
    return result;
}

// Public API implementation

Client* client_create(const char* metadata_server_host, int metadata_server_port) {
    Client* client = (Client*)malloc(sizeof(Client));
    client->metadata_host = strdup_safe(metadata_server_host);
    client->metadata_port = metadata_server_port;
    client->metadata_socket = -1;
    client->metadata_cache = NULL;
    client->chunk_size = CHUNK_SIZE;
    
    client_connect_to_metadata_server(client);
    return client;
}

void client_destroy(Client* client) {
    if (!client) return;
    
    client_disconnect_from_metadata_server(client);
    
    // Free cache
    CacheEntry* cache_entry = client->metadata_cache;
    while (cache_entry) {
        CacheEntry* next = cache_entry->next;
        free(cache_entry->file_path);
        chunk_list_free(&cache_entry->chunks);
        free(cache_entry);
        cache_entry = next;
    }
    
    free(client->metadata_host);
    free(client);
}

FileHandle* client_create_file(Client* client, const char* file_path) {
    printf("\n=== CLIENT: CREATING FILE ===\n");
    printf("File Path: %s\n", file_path);
    printf("=============================\n\n");
    
    if (client->metadata_socket < 0) {
        client_connect_to_metadata_server(client);
    }
    
    char request[1024];
    snprintf(request, sizeof(request), "CREATE_FILE %s", file_path);
    tcp_send_data(client->metadata_socket, request, strlen(request));
    
    size_t response_len;
    char* response = tcp_receive_data(client->metadata_socket, 1024, &response_len);
    free(response);
    
    FileHandle* handle = (FileHandle*)malloc(sizeof(FileHandle));
    handle->file_path = strdup_safe(file_path);
    handle->chunks.head = NULL;
    handle->chunks.tail = NULL;
    handle->chunks.count = 0;
    
    cache_get_or_create(client, file_path);
    
    return handle;
}

bool client_write(Client* client, FileHandle* handle, size_t offset, const char* data, size_t data_len) {
    size_t start_chunk = offset / client->chunk_size;
    size_t end_chunk = (offset + data_len - 1) / client->chunk_size;
    
    chunk_list_free(&handle->chunks);
    client_get_chunk_locations(client, handle->file_path, &handle->chunks);
    
    size_t current_chunk_count = handle->chunks.count;
    if (current_chunk_count <= end_chunk) {
        size_t chunks_needed = end_chunk + 1 - current_chunk_count;
        ChunkList new_chunks;
        new_chunks.head = NULL;
        new_chunks.tail = NULL;
        new_chunks.count = 0;
        
        client_allocate_chunks(client, handle->file_path, chunks_needed, &new_chunks);
        
        ChunkEntry* entry = new_chunks.head;
        while (entry) {
            chunk_list_append(&handle->chunks, entry->chunk_id, entry->server);
            entry = entry->next;
        }
    }
    
    printf("\n=== CLIENT: WRITE OPERATION ===\n");
    printf("File: %s\n", handle->file_path);
    printf("Write Offset: %zu\n", offset);
    printf("Data Length: %zu bytes\n", data_len);
    printf("Total Chunks Needed: %zu (from chunk %zu to %zu)\n", end_chunk - start_chunk + 1, start_chunk, end_chunk);
    printf("Chunk Size: %zu bytes\n", client->chunk_size);
    printf("Full Data Preview (first 100 bytes): ");
    for (size_t i = 0; i < data_len && i < 100; i++) {
        unsigned char c = data[i];
        if (c >= 32 && c < 127) printf("%c", c);
        else printf("\\x%02x", c);
    }
    if (data_len > 100) printf("...");
    printf("\n");
    printf("===============================\n\n");
    
    // Write data to chunks
    size_t data_offset = 0;
    for (size_t chunk_idx = start_chunk; chunk_idx <= end_chunk && data_offset < data_len; chunk_idx++) {
        size_t chunk_start_offset = chunk_idx * client->chunk_size;
        size_t chunk_data_start = (offset > chunk_start_offset) ? (offset - chunk_start_offset) : 0;
        size_t chunk_data_end = ((offset + data_len) < (chunk_start_offset + client->chunk_size)) 
            ? (offset + data_len - chunk_start_offset) 
            : client->chunk_size;
        size_t chunk_data_size = chunk_data_end - chunk_data_start;
        
        ChunkEntry* chunk_entry = chunk_list_get(&handle->chunks, chunk_idx);
        
        char* chunk_data = (char*)malloc(client->chunk_size);
        memset(chunk_data, 0, client->chunk_size);
        
        // Only read existing data if we're writing in the middle/end of a chunk (not from start)
        if (chunk_data_start > 0) {
            size_t existing_len;
            char* existing_data = client_read_chunk_from_server(chunk_entry->server, chunk_entry->chunk_id, &existing_len);
            if (existing_data && existing_len > 0) {
                size_t copy_len = (existing_len < client->chunk_size) ? existing_len : client->chunk_size;
                memcpy(chunk_data, existing_data, copy_len);
                free(existing_data);
            }
        }
        
        // Merge new data into chunk
        memcpy(chunk_data + chunk_data_start, data + data_offset, chunk_data_size);
        
        printf("\n=== CLIENT: WRITING CHUNK ===\n");
        printf("Chunk Index: %zu\n", chunk_idx);
        printf("Chunk ID: %s\n", chunk_entry->chunk_id);
        printf("Server: %s\n", chunk_entry->server);
        printf("Chunk Start Offset: %zu\n", chunk_start_offset);
        printf("Data Start in Chunk: %zu\n", chunk_data_start);
        printf("Data End in Chunk: %zu\n", chunk_data_end);
        printf("Data Size in Chunk: %zu bytes\n", chunk_data_size);
        printf("Total Chunk Size: %zu bytes\n", client->chunk_size);
        printf("Data Being Written (first 50 bytes): ");
        for (size_t i = 0; i < chunk_data_size && i < 50; i++) {
            unsigned char c = data[data_offset + i];
            if (c >= 32 && c < 127) printf("%c", c);
            else printf("\\x%02x", c);
        }
        if (chunk_data_size > 50) printf("...");
        printf("\n");
        printf("Chunk Data Area: [");
        for (size_t i = 0; i < client->chunk_size && i < 50; i++) {
            printf("%02x ", (unsigned char)chunk_data[i]);
        }
        if (client->chunk_size > 50) printf("...");
        printf("]\n");
        printf("==============================\n\n");
        
        client_write_chunk_to_server(chunk_entry->server, chunk_entry->chunk_id, chunk_data, client->chunk_size);
        
        free(chunk_data);
        data_offset += chunk_data_size;
    }
    
    return true;
}

char* client_read(Client* client, FileHandle* handle, size_t offset, size_t length, size_t* out_length) {
    printf("\n=== CLIENT: READ OPERATION ===\n");
    printf("File: %s\n", handle->file_path);
    printf("Read Offset: %zu\n", offset);
    printf("Read Length: %zu bytes\n", length);
    printf("==============================\n\n");
    
    chunk_list_free(&handle->chunks);
    client_get_chunk_locations(client, handle->file_path, &handle->chunks);
    
    size_t start_chunk = offset / client->chunk_size;
    size_t end_chunk = ((offset + length - 1) / client->chunk_size);
    if (end_chunk >= handle->chunks.count) {
        end_chunk = handle->chunks.count - 1;
    }
    
    char* result = (char*)malloc(length + 1);
    
    size_t remaining = length;
    size_t current_offset = offset;
    size_t result_pos = 0;
    
    for (size_t chunk_idx = start_chunk; chunk_idx <= end_chunk && remaining > 0; chunk_idx++) {
        size_t chunk_start_offset = chunk_idx * client->chunk_size;
        size_t chunk_data_start = current_offset - chunk_start_offset;
        size_t chunk_data_size = (remaining < (client->chunk_size - chunk_data_start)) 
            ? remaining 
            : (client->chunk_size - chunk_data_start);
        
        ChunkEntry* chunk_entry = chunk_list_get(&handle->chunks, chunk_idx);
        
        printf("\n=== CLIENT: READING CHUNK ===\n");
        printf("Chunk Index: %zu\n", chunk_idx);
        printf("Chunk ID: %s\n", chunk_entry->chunk_id);
        printf("Server: %s\n", chunk_entry->server);
        printf("Chunk Start Offset: %zu\n", chunk_start_offset);
        printf("Reading from chunk offset: %zu\n", chunk_data_start);
        printf("Reading %zu bytes from chunk\n", chunk_data_size);
        printf("==============================\n\n");
        
        size_t chunk_data_len;
        char* chunk_data = client_read_chunk_from_server(chunk_entry->server, chunk_entry->chunk_id, &chunk_data_len);
        
        if (!chunk_data || chunk_data_len == 0) {
            fprintf(stderr, "Error: Failed to read chunk %s from server %s\n", 
                    chunk_entry->chunk_id, chunk_entry->server);
            if (chunk_data) free(chunk_data);
            break;
        }
        
        if (chunk_data_start < chunk_data_len) {
            size_t extract_size = (chunk_data_size < (chunk_data_len - chunk_data_start)) 
                ? chunk_data_size 
                : (chunk_data_len - chunk_data_start);
            memcpy(result + result_pos, chunk_data + chunk_data_start, extract_size);
            result_pos += extract_size;
            remaining -= extract_size;
            current_offset += extract_size;
        } else {
            free(chunk_data);
            break;
        }
        
        free(chunk_data);
    }
    
    result[result_pos] = '\0';
    if (out_length) *out_length = result_pos;
    return result;
}

void client_close_file(FileHandle* handle) {
    free(handle->file_path);
    chunk_list_free(&handle->chunks);
    free(handle);
}

