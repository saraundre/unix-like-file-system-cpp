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
- **Persistence** to a disk image file, `ufs.sys`, created and formatted automatically on first run
- **Input validation** with clear errors for bad paths, invalid or duplicate names, oversized files and a full disk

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
| `deleteDir` | Delete a directory |
| `changeDir` | Change the working directory |
| `dir` | List the working directory with type, size and creation time |
| `cp` | Copy a file block by block |
| `sum` | Report used and free blocks and inodes |
| `format` | Re-initialise the disk |
| `help` | List the commands |
| `exit` | Close the file system |

## Sample session

<p align="center">
  <img src="docs/images/create-files.png" width="420" alt="Creating and listing files">
  <img src="docs/images/create-dirs.png" width="420" alt="Creating directories">
</p>
<p align="center">
  <img src="docs/images/disk-usage.png" width="420" alt="Disk usage report">
</p>

## Documentation

The [technical guide](docs/README.md) teaches how the system works from first principles, in eight illustrated chapters: disk layout, inodes and block addressing, directories and paths, free space allocation, every operation step by step, persistence and crash consistency, and how these ideas carry into FFS, ext2, ext3 and ext4.

## Build and run

The implementation is a single source file, `OS_UnixFS.cpp`, using only the C++ standard library. It was developed with Visual Studio on Windows:

1. Create an empty C++ console project.
2. Add `OS_UnixFS.cpp` to the project.
3. Build and run. On first start the program creates and formats `ufs.sys` in the working directory.
