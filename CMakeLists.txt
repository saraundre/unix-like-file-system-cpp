cmake_minimum_required(VERSION 3.10)
project(unix_like_file_system CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(ufs
    src/main.cpp
    src/disk.cpp
    src/inode.cpp
    src/directory.cpp
    src/operations.cpp
    src/ui.cpp
)

if(MSVC)
    target_compile_definitions(ufs PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(ufs PRIVATE /W4)
else()
    target_compile_options(ufs PRIVATE -Wall -Wextra)
endif()
