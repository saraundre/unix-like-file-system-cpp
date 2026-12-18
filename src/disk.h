// disk.h
// The disk image and the metadata kept in memory: superblock, bitmaps and
// the working directory. Also inode and block allocation.

#pragma once

#include <fstream>
#include "structures.h"

// ---------------------------------------------------------------------------
// Global state
// ---------------------------------------------------------------------------

extern std::fstream fs;               // the open disk image
extern SuperBlock   sb;               // in-memory copy of the superblock
extern bool         inodeBmp[INODE_NUM];  // true = inode in use
extern bool         blockBmp[BLOCK_NUM];  // true = block in use
extern int          currDirInodeAddr;     // inode address of the working directory

// Address of the root directory's inode (always inode 0).
int rootInodeAddr();

// ---------------------------------------------------------------------------
// Start-up and formatting
// ---------------------------------------------------------------------------

// Opens the disk image, creating and formatting it if it does not exist
// or is not a valid image. Loads the superblock and bitmaps into memory.
void Load();

// Erases the disk and builds an empty file system with a root directory.
void format();

// ---------------------------------------------------------------------------
// Writing metadata back to disk
// ---------------------------------------------------------------------------

void updateSuperBlock();
void updateInodeBmp();
void updateBlockBmp();
void saveMetadata();      // all three of the above

// ---------------------------------------------------------------------------
// Allocation (first fit)
// ---------------------------------------------------------------------------

int  ialloc();                 // returns an inode address, or -1 if none are free
int  balloc();                 // returns a block address, or -1 if none are free
void ifree(int inodeAddr);
void bfree(int blockAddr);

// ---------------------------------------------------------------------------
// Raw I/O helpers
// ---------------------------------------------------------------------------

inode readInode(int inodeAddr);
void  writeInode(int inodeAddr, const inode& node);

void bclear(int blockAddr);     // fills a block with zero bytes
void bwrite(int blockAddr);    // fills a block with generated test content
