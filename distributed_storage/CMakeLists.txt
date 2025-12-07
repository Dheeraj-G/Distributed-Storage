cmake_minimum_required(VERSION 3.10)
project(DistributedStorage C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Include directories
include_directories(${CMAKE_SOURCE_DIR})

# TCP helpers library
add_library(tcp_helpers
    utils/tcp_helpers.c
)

# Client library
add_library(client_lib
    client/client_lib.c
)
target_link_libraries(client_lib tcp_helpers)

# Data server executable
add_executable(data_server
    data_server/data_server.c
)
target_link_libraries(data_server tcp_helpers)
target_compile_options(data_server PRIVATE -pthread)
target_link_options(data_server PRIVATE -pthread)

# Metadata server executable
add_executable(metadata_server
    metadata_server/metadata_server.c
)
target_link_libraries(metadata_server tcp_helpers)
target_compile_options(metadata_server PRIVATE -pthread)
target_link_options(metadata_server PRIVATE -pthread)

# Demo executable
add_executable(demo
    demo.c
)
target_link_libraries(demo client_lib tcp_helpers)
target_compile_options(demo PRIVATE -pthread)
target_link_options(demo PRIVATE -pthread)

# Test executable
add_executable(test_write_read
    tests/test_write_read.c
)
target_link_libraries(test_write_read client_lib tcp_helpers)
target_compile_options(test_write_read PRIVATE -pthread)
target_link_options(test_write_read PRIVATE -pthread)
