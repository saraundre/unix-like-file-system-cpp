// inode.cpp
// Direct and single-indirect block addressing.
//
//   inode
//   +--------------+
//   | direct[0..9] | ---> data blocks 0 to 9
//   | indirect     | ---> [ addr | addr | ... 256 addresses ] ---> data blocks 10 to 265
//   +--------------+

#include "inode.h"

#include <ctime>
#include "disk.h"

using namespace std;

inode newInode(bool type, int inodeAddr)
{
    inode node{};
    node.type       = type;
    node.inodeID    = (unsigned short)((inodeAddr - sb.inodeBlockStartAddr) / INODE_SIZE);
    node.fileSize   = 0;
    node.cntItem    = 0;
    node.createTime = time(nullptr);
    for (int i = 0; i < DIRECT_BLOCK_NUM; i++)
        node.directBlockAddr[i] = -1;
    node.indirectBlockAddr = -1;
    return node;
}

int getBlockAddr(const inode& node, int n)
{
    // Blocks 0 to 9: the address is stored in the inode itself.
    if (n < DIRECT_BLOCK_NUM)
        return node.directBlockAddr[n];

    // Block 10 and beyond: read the address from the indirect block.
    int k = n - DIRECT_BLOCK_NUM;
    int blockAddr;
    fs.seekg(node.indirectBlockAddr + k * ADDR_SIZE, ios::beg);
    fs.read((char*)&blockAddr, ADDR_SIZE);
    return blockAddr;
}

int allocBlock(inode& node, int n)
{
    int blockAddr = balloc();

    if (n < DIRECT_BLOCK_NUM)
    {
        node.directBlockAddr[n] = blockAddr;
        return blockAddr;
    }

    // First block past the direct pointers: create the indirect block.
    if (node.indirectBlockAddr == -1)
    {
        node.indirectBlockAddr = balloc();
        bclear(node.indirectBlockAddr);
    }

    // Record the new block's address in slot n - 10 of the indirect block.
    int k = n - DIRECT_BLOCK_NUM;
    fs.seekp(node.indirectBlockAddr + k * ADDR_SIZE, ios::beg);
    fs.write((const char*)&blockAddr, ADDR_SIZE);
    return blockAddr;
}

int blocksNeeded(int dataBlocks)
{
    return dataBlocks + (dataBlocks > DIRECT_BLOCK_NUM ? 1 : 0);
}

void freeBlocks(const inode& node, int dataBlocks)
{
    for (int i = 0; i < dataBlocks; i++)
        bfree(getBlockAddr(node, i));

    if (node.indirectBlockAddr != -1)
        bfree(node.indirectBlockAddr);
}
