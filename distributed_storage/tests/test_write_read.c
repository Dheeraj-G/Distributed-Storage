#include "../client/client_lib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

int main() {
    printf("=== Test: Write and Read ===\n");
    
    // Configuration - assumes servers are running
    Client* client = client_create("127.0.0.1", 8080);
    assert(client != NULL);
    
    // Test 1: Create file
    printf("\n[Test 1] Creating file '/test/test_file.txt'...\n");
    FileHandle* handle = client_create_file(client, "/test/test_file.txt");
    assert(handle != NULL);
    printf("✓ File created successfully\n");
    
    // Test 2: Write data
    const char* test_data = "This is test data for the distributed storage system.";
    printf("\n[Test 2] Writing data...\n");
    int write_success = client_write(client, handle, 0, test_data, strlen(test_data));
    assert(write_success);
    printf("✓ Data written successfully\n");
    
    // Test 3: Read data
    printf("\n[Test 3] Reading data back...\n");
    size_t read_len;
    char* read_data = client_read(client, handle, 0, strlen(test_data), &read_len);
    assert(read_data != NULL && read_len > 0);
    printf("✓ Data read successfully\n");
    
    // Test 4: Verify data matches
    printf("\n[Test 4] Verifying data integrity...\n");
    if (read_len == strlen(test_data) && memcmp(read_data, test_data, read_len) == 0) {
        printf("✓ Data matches perfectly!\n");
    } else {
        fprintf(stderr, "✗ Data mismatch!\n");
        fprintf(stderr, "  Original: %s\n", test_data);
        fprintf(stderr, "  Read:     %.*s\n", (int)read_len, read_data);
        assert(0);
    }
    
    free(read_data);
    
    // Test 5: Write at offset
    printf("\n[Test 5] Writing data at offset 10...\n");
    const char* new_data = "NEW";
    int write_offset_success = client_write(client, handle, 10, new_data, strlen(new_data));
    assert(write_offset_success);
    printf("✓ Data written at offset successfully\n");
    
    // Test 6: Read partial data
    printf("\n[Test 6] Reading partial data...\n");
    size_t partial_len;
    char* partial_data = client_read(client, handle, 0, 20, &partial_len);
    assert(partial_data != NULL && partial_len > 0);
    printf("✓ Partial data read: %.*s\n", (int)partial_len, partial_data);
    
    free(partial_data);
    client_close_file(handle);
    client_destroy(client);
    
    printf("\n=== All tests passed! ===\n");
    return 0;
}

