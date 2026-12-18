// inode.h
// Mapping a file's logical block numbers (0, 1, 2, ...) to disk addresses
// through the inode's 10 direct pointers and its single-indirect block.

#pragma once

#include "structures.h"

// Returns an empty inode of the given type, with no blocks attached.
inode newInode(bool type, int inodeAddr);

// Disk address of logical block n of the inode.
int getBlockAddr(const inode& node, int n);

// Allocates logical block n for the inode (and its indirect block, if this is
// the first block past the direct pointers). Returns the new block's address.
// The caller must check that enough blocks are free beforehand.
int allocBlock(inode& node, int n);

// Number of disk blocks needed to hold `dataBlocks` blocks of data,
// including the indirect block when one is required.
int blocksNeeded(int dataBlocks);

// Frees the first `dataBlocks` data blocks of the inode, and its indirect
// block if it has one.
void freeBlocks(const inode& node, int dataBlocks);
