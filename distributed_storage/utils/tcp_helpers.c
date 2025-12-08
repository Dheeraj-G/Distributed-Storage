#include "tcp_helpers.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>

bool tcp_send_data(int socket_fd, const char* data, size_t data_len) {
    uint32_t length = htonl((uint32_t)data_len);
    ssize_t sent = send(socket_fd, &length, sizeof(length), 0);
    if (sent != sizeof(length)) {
        return false;
    }
    
    size_t total_sent = 0;
    while (total_sent < data_len) {
        sent = send(socket_fd, data + total_sent, data_len - total_sent, 0);
        if (sent <= 0) {
            return false;
        }
        total_sent += sent;
    }
    return true;
}

char* tcp_receive_data(int socket_fd, size_t max_length, size_t* out_length) {
    uint32_t length;
    ssize_t received = recv(socket_fd, &length, sizeof(length), MSG_WAITALL);
    if (received <= 0 || received != sizeof(length)) {
        // Connection closed or error
        if (out_length) *out_length = 0;
        return NULL;
    }
    length = ntohl(length);
    
    // Sanity check: prevent huge allocations
    if (length > max_length || length == 0) {
        if (out_length) *out_length = 0;
        return NULL;
    }
    
    char* buffer = (char*)malloc(length + 1);
    if (!buffer) {
        if (out_length) *out_length = 0;
        return NULL;
    }
    
    received = recv(socket_fd, buffer, length, MSG_WAITALL);
    if (received <= 0 || received != (ssize_t)length) {
        // Connection closed or error
        free(buffer);
        if (out_length) *out_length = 0;
        return NULL;
    }
    
    buffer[length] = '\0';
    if (out_length) *out_length = length;
    return buffer;
}

int tcp_create_server_socket(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);
    
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        return -1;
    }
    if (listen(server_fd, 10) < 0) {
        return -1;
    }
    
    return server_fd;
}

int tcp_accept_connection(int server_socket) {
    struct sockaddr_in client_address;
    socklen_t client_len = sizeof(client_address);
    int client_fd = accept(server_socket, (struct sockaddr*)&client_address, &client_len);
    return client_fd;
}

int tcp_connect_to_server(const char* host, int port) {
    int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    
    struct sockaddr_in server_address;
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(port);
    inet_pton(AF_INET, host, &server_address.sin_addr);
    if (connect(socket_fd, (struct sockaddr*)&server_address, sizeof(server_address)) < 0) {
        close(socket_fd);
        return -1;
    }
    
    return socket_fd;
}

void tcp_close_socket(int socket_fd) {
    close(socket_fd);
}

