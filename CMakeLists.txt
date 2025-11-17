cmake_minimum_required(VERSION 3.16)
project(panasonic_whispergreen_uart LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(whispergreen STATIC
    src/packet.cpp
    src/capture_parser.cpp
    src/decoder.cpp
)
target_include_directories(whispergreen PUBLIC include)

add_executable(whispergreen-dump apps/dump_capture.cpp)
target_link_libraries(whispergreen-dump PRIVATE whispergreen)




