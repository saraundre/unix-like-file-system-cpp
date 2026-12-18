// structures.h
// The three records stored on disk: the superblock, the inode and the
// directory entry. They are read and written as raw bytes, so their layout
// must stay fixed.

#pragma once

#include <ctime>
#include "config.h"

// Describes the whole file system. Stored in block 0.
struct SuperBlock
{
    int magic;                       // UFS_MAGIC on a formatted image

    unsigned short totalInodeNum;    // 1,024
    unsigned short totalBlockNum;    // 16,384
    unsigned short freeInodeNum;     // updated on every allocation and free
    unsigned short freeBlockNum;
    unsigned short superBlockSize;

    // Start address of each region, so the disk describes its own layout.
    int sbStartAddr;
    int inodeBmpStartAddr;
    int blockBmpStartAddr;
    int inodeBlockStartAddr;
    int dataBlockStartAddr;
};

// Describes one file or directory. Stored in the inode table.
struct inode
{
    bool           type;                              // TYPE_FILE or TYPE_DIR
    unsigned short inodeID;                           // index in the inode table
    int            fileSize;                          // size in bytes (0 for directories)
    int            cntItem;                           // file: data blocks; directory: entries
    time_t         createTime;                        // creation timestamp
    int            directBlockAddr[DIRECT_BLOCK_NUM]; // addresses of the first 10 blocks
    int            indirectBlockAddr;                 // block holding further addresses, or -1
};

// One name-to-inode mapping inside a directory block.
struct DirItem
{
    char itemname[MAX_NAME_SIZE];   // name, terminated by '\0'
    int  inodeAddr;                 // byte address of the item's inode
};

static_assert(sizeof(SuperBlock) <= BLOCK_SIZE, "superblock must fit in one block");
static_assert(sizeof(inode) <= INODE_SIZE, "inode must fit in its slot");
static_assert(sizeof(DirItem) == DIR_ENTRY_SIZE, "directory entry must be exactly 32 bytes");
