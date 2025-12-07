#ifndef TCP_HELPERS_H
#define TCP_HELPERS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Send data over TCP socket
bool tcp_send_data(int socket_fd, const char* data, size_t data_len);

// Receive data from TCP socket (reads until newline or specified length)
// Returns allocated string (caller must free) or NULL on error
char* tcp_receive_data(int socket_fd, size_t max_length, size_t* out_length);

// Create a TCP server socket and bind to port
int tcp_create_server_socket(int port);

// Accept a client connection
int tcp_accept_connection(int server_socket);

// Connect to a TCP server
int tcp_connect_to_server(const char* host, int port);

// Close socket
void tcp_close_socket(int socket_fd);

#endif // TCP_HELPERS_H
