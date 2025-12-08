#include "client/client_lib.h"
#include "utils/tcp_helpers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <limits.h>
#include <errno.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>

static char* get_absolute_path(const char* relative_path) {
    char* resolved_path = (char*)malloc(PATH_MAX);
    realpath(relative_path, resolved_path);
    return resolved_path;
}

// Clear chunks directory
static void clear_chunks_directory(const char* chunks_dir) {
    DIR* dir = opendir(chunks_dir);
    if (!dir) {
        // Directory doesn't exist, create it
        mkdir(chunks_dir, 0755);
        return;
    }
    
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        char file_path[PATH_MAX];
        snprintf(file_path, sizeof(file_path), "%s/%s", chunks_dir, entry->d_name);
        
        struct stat st;
        if (stat(file_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                // Recursively remove directory
                clear_chunks_directory(file_path);
                rmdir(file_path);
            } else {
                // Remove file
                unlink(file_path);
            }
        }
    }
    closedir(dir);
}



int main() {
    printf("=== Distributed Storage System Demo ===\n");
    
    // Clear chunks directory at start
    printf("\n[0] Clearing chunks directory...\n");
    clear_chunks_directory("chunks");
    printf("Chunks directory cleared.\n");
    
    char* metadata_server_path = get_absolute_path("bin/metadata_server");
    char* data_server_path = get_absolute_path("bin/data_server");
    int metadata_port = 8080;
    int data_server1_port = 8081;
    int data_server2_port = 8082;
    const char* metadata_host = "127.0.0.1";
    
    char data_server1[256];
    char data_server2[256];
    snprintf(data_server1, sizeof(data_server1), "127.0.0.1:%d", data_server1_port);
    snprintf(data_server2, sizeof(data_server2), "127.0.0.1:%d", data_server2_port);
    
    pid_t child_pids[3];
    int child_count = 0;
    FileHandle* handle = NULL;
    Client* client_ptr = NULL;
    
    
    printf("\n[1] Starting metadata server on port %d...\n", metadata_port);
    pid_t metadata_pid = fork();
    if (metadata_pid == 0) {
        execl(metadata_server_path, "metadata_server", 
              "8080", data_server1, data_server2, NULL);
        exit(1);
    } else {
        child_pids[child_count++] = metadata_pid;
    }
    
    printf("[2] Starting data server 1 on port %d...\n", data_server1_port);
    pid_t data1_pid = fork();
    if (data1_pid == 0) {
        char port_str[16];
        snprintf(port_str, sizeof(port_str), "%d", data_server1_port);
        execl(data_server_path, "data_server", port_str, NULL);
        exit(1);
    } else {
        child_pids[child_count++] = data1_pid;
    }
    
    printf("[3] Starting data server 2 on port %d...\n", data_server2_port);
    pid_t data2_pid = fork();
    if (data2_pid == 0) {
        char port_str[16];
        snprintf(port_str, sizeof(port_str), "%d", data_server2_port);
        execl(data_server_path, "data_server", port_str, NULL);
        exit(1);
    } else {
        child_pids[child_count++] = data2_pid;
    }
    
    printf("\nWaiting for servers to initialize...\n");
    usleep(500000);
    
    // Create client and test the system
    printf("\n[4] Creating client...\n");
    client_ptr = client_create(metadata_host, metadata_port);
    
    // Generate unique filename with timestamp to avoid conflicts
    time_t now = time(NULL);
    char test_file_path[256];
    snprintf(test_file_path, sizeof(test_file_path), "/test/demo_file_%ld.txt", now);
    
    printf("[5] Creating file '%s'...\n", test_file_path);
    handle = client_create_file(client_ptr, test_file_path);
    
    const char* test_data = "Hello, Distributed Storage System! This is a test string that is longer than 50 bytes so it will be split across multiple chunks and stored on different data servers for demonstration purposes.";
    printf("[6] Writing data: \"%s\"\n", test_data);
    
    client_write(client_ptr, handle, 0, test_data, strlen(test_data));
    
    printf("[7] Reading data back...\n");
    size_t read_len;
    char* read_data = client_read(client_ptr, handle, 0, strlen(test_data), &read_len);
    
    printf("\n=== Results ===\n");
    printf("Original: %s\n", test_data);
    printf("Read:     %.*s\n", (int)read_len, read_data ? read_data : "(null)");
    
    free(read_data);
    client_close_file(handle);
    client_destroy(client_ptr);
    
    printf("\nShutting down servers...\n");
    for (int i = 0; i < child_count; i++) {
        kill(child_pids[i], SIGTERM);
        waitpid(child_pids[i], NULL, 0);
    }
    
    free(metadata_server_path);
    free(data_server_path);
    
    printf("\nDemo completed.\n");
    return 0;
}

