# Technical Guide

This guide explains how the file system in this repository works, starting from first principles. Each chapter covers the theory behind one part of a Unix-style file system and then shows how the code in [`src/`](../src) implements it, with worked examples that can be checked against the running program.

No prior knowledge of file systems is assumed. Familiarity with C++ structs, arrays and binary file I/O helps for the implementation sections.

## Chapters

| # | Chapter | Covers |
|---|---|---|
| 1 | [What a file system does](01-what-a-file-system-does.md) | Storage devices, blocks, data versus metadata, the Unix model |
| 2 | [Disk layout and the superblock](02-disk-layout-and-superblock.md) | Partitioning a disk into regions, the superblock, byte-level layout |
| 3 | [Inodes and block addressing](03-inodes-and-block-addressing.md) | The inode, direct and indirect pointers, maximum file size |
| 4 | [Directories and path resolution](04-directories-and-paths.md) | Directories as files, `.` and `..`, walking a path |
| 5 | [Free space allocation](05-free-space-allocation.md) | Bitmaps, free lists, first-fit search, fragmentation |
| 6 | [Operations, step by step](06-operations-walkthrough.md) | What happens on disk for every shell command |
| 7 | [Persistence and consistency](07-persistence-and-consistency.md) | The disk image, write ordering, crashes, fsck and journaling |
| 8 | [From here to real file systems](08-real-file-systems.md) | FFS, ext2, ext3, ext4 and how they extend these ideas |

A [glossary](#glossary) of terms follows below.

## The system in one page

```
                       ufs.sys  (16 MB disk image)
+------------+--------------+--------------+-----------------+---------------------+
| Superblock | Inode bitmap | Block bitmap |   Inode table   |     Data blocks     |
|  1 block   | 1,024 bytes  | 16,384 bytes |   128 blocks    |  file and directory |
|            |  (1 block)   |  (16 blocks) | 1,024 x 128 B   |      contents       |
+------------+--------------+--------------+-----------------+---------------------+
      |              |              |               |
      |              |              |               +-- one inode per file or directory:
      |              |              |                   type, size, time, 10 direct
      |              |              |                   pointers, 1 indirect pointer
      |              |              +-- which blocks are in use
      |              +-- which inodes are in use
      +-- sizes, free counts, and the start address of every region
```

| Parameter | Value |
|---|---|
| Disk size | 16 MB (16,384 blocks of 1 KB) |
| Inodes | 1,024 of 128 bytes |
| Block pointers per inode | 10 direct, 1 single-indirect |
| Directory entry | 32 bytes: 28-byte name, 4-byte inode address |
| Metadata overhead | 146 blocks (0.9% of the disk) |

## Glossary

| Term | Meaning |
|---|---|
| **Block** | The fixed-size unit in which the file system reads, writes and allocates space. Here, 1,024 bytes. |
| **Superblock** | The record at the start of the disk that describes the file system as a whole. |
| **Inode** | Index node. A fixed-size record describing one file or directory: its type, size, timestamps and where its data lives. |
| **Inode number** | The position of an inode in the inode table. Here stored as `inodeID`. |
| **Direct pointer** | An inode field holding the address of a data block. |
| **Indirect pointer** | An inode field holding the address of a block that contains further block addresses. |
| **Bitmap** | An array with one entry per inode or block, marking it used or free. |
| **Directory entry** | A record inside a directory mapping a name to an inode. Here, `DirItem`. |
| **Path resolution** | Turning a path such as `/dir1/file1` into the inode it names, one component at a time. |
| **Metadata** | Data about data: the superblock, bitmaps, inodes and directory entries. |
| **Internal fragmentation** | Space wasted inside a block when a file does not fill its last block. |
| **External fragmentation** | Free space split into scattered pieces, so a file's blocks cannot sit together. |
| **Disk image** | An ordinary file that holds the bytes of a whole virtual disk. Here, `ufs.sys`. |
| **Magic number** | A fixed value stored in the superblock so a program can recognise a valid disk image. Here, `0x55465331`. |
| **Orphan** | An inode or block marked as used that no directory entry leads to. |
