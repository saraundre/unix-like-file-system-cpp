# Unix-Style File System in C++

A Unix-style file system implemented from scratch in C++. It formats a 16 MB virtual disk, manages it in 1 KB blocks through a superblock, inodes and allocation bitmaps, and exposes a command shell for creating, copying, listing and deleting files and directories. All state is stored in a single disk image, so the file system persists between sessions.

<p align="center">
  <img src="docs/images/disk-layout.png" width="560" alt="Disk layout: superblock, inode bitmap, block bitmap, inode table and data space">
</p>

## Features

- **Inode-based storage** with 1,024 inodes of 128 bytes, each holding 10 direct block pointers and 1 indirect block pointer
- **Bitmap allocation** for inodes and data blocks
- **Hierarchical directories** built from directory entries that map names to inode addresses
- **Absolute and relative paths**, resolved against the root or the current directory
- **Persistence** to a disk image file, `ufs.sys`, created and formatted automatically on first run and checked against a magic number on every start
- **Input validation** with clear errors for bad paths, invalid or duplicate names, oversized files, non-empty directories and a full disk

## Disk layout

| Region | Size | Contents |
|---|---|---|
| Superblock | 1 block | Totals and free counts for inodes and blocks, start address of every region |
| Inode bitmap | 1,024 entries | Which inodes are in use |
| Block bitmap | 16,384 entries | Which data blocks are in use |
| Inode table | 128 blocks | 1,024 inodes of 128 bytes |
| Data space | Remainder | File and directory contents in 1 KB blocks |

## Commands

| Command | Description |
|---|---|
| `createFile` | Create a file of a given size in KB |
| `deleteFile` | Delete a file and free its blocks |
| `createDir` | Create a directory |
| `deleteDir` | Delete an empty directory |
| `changeDir` | Change the working directory; accepts `..` and absolute paths |
| `dir` | List the working directory with type, size and creation time |
| `cat` | Print a file's contents |
| `cp` | Copy a file block by block |
| `sum` | Report used and free blocks and inodes |
| `format` | Re-initialise the disk |
| `help` | List the commands |
| `exit` | Close the file system |

## Sample session

<p align="center">
  <img src="docs/images/session-files.png" width="640" alt="Creating a file and directories, then listing them">
</p>
<p align="center">
  <img src="docs/images/session-sum.png" width="720" alt="Disk usage report">
</p>

## Documentation

The [technical guide](docs/README.md) teaches how the system works from first principles, in eight illustrated chapters: disk layout, inodes and block addressing, directories and paths, free space allocation, every operation step by step, persistence and crash consistency, and how these ideas carry into FFS, ext2, ext3 and ext4.

## Build and run

The code uses only the C++17 standard library, with no platform-specific calls.

With CMake:

```sh
cmake -S . -B build
cmake --build build
```

This produces `build/ufs` (`ufs.exe` on Windows; with Visual Studio generators it is placed under `build/Debug/` or `build/Release/`).

Or compile directly:

```sh
g++ -std=c++17 -O2 -o ufs src/*.cpp
./ufs
```

On first start the program creates and formats `ufs.sys` in the working directory. Type `help` for the list of commands.

## Project structure

| File | Responsibility |
|---|---|
| [`src/config.h`](src/config.h) | Disk geometry and every limit derived from it |
| [`src/structures.h`](src/structures.h) | On-disk structures: superblock, inode, directory entry |
| [`src/disk.cpp`](src/disk.cpp) | Loading and formatting the image, bitmap allocation, raw reads and writes |
| [`src/inode.cpp`](src/inode.cpp) | Direct and indirect block addressing |
| [`src/directory.cpp`](src/directory.cpp) | Directory entries, path parsing and resolution, name rules |
| [`src/operations.cpp`](src/operations.cpp) | The shell commands |
| [`src/ui.cpp`](src/ui.cpp) | Console formatting: messages, sizes, dates, usage bars |
| [`src/main.cpp`](src/main.cpp) | Banner, help and the command loop |
