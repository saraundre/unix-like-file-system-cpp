// disk.cpp
// Disk image management, metadata persistence and first-fit allocation.

#include "disk.h"

#include <cstdlib>
#include <cstring>
#include <iostream>

#include "operations.h"   // addDir, used to create the root directory

using namespace std;

// ---------------------------------------------------------------------------
// Global state
// ---------------------------------------------------------------------------

fstream    fs;
SuperBlock sb;
bool       inodeBmp[INODE_NUM];
bool       blockBmp[BLOCK_NUM];
int        currDirInodeAddr = INODE_TABLE_START_ADDR;

int rootInodeAddr()
{
    return sb.inodeBlockStartAddr;   // inode 0 is always the root
}

// ---------------------------------------------------------------------------
// Start-up and formatting
// ---------------------------------------------------------------------------

// Opens the image for reading and writing. Returns false if it does not exist.
static bool openImage()
{
    fs.clear();
    fs.open(FILENAME, ios_base::binary | ios_base::in | ios_base::out);
    return fs.is_open();
}

void Load()
{
    if (!openImage())
    {
        // No image yet: create an empty file, reopen it and format it.
        ofstream create(FILENAME, ios_base::binary);
        create.close();
        openImage();
        cout << "  No disk image found. Created and formatted " << FILENAME << ".\n\n";
        format();
        return;
    }

    fs.seekg(SB_START_ADDR, ios::beg);
    fs.read((char*)&sb, sizeof(SuperBlock));

    if (!fs || sb.magic != UFS_MAGIC)
    {
        // Unreadable or foreign image: start again with a clean disk.
        cout << "  " << FILENAME << " is not a valid disk image. Reformatting.\n\n";
        fs.clear();
        format();
        return;
    }

    fs.seekg(sb.inodeBmpStartAddr, ios::beg);
    fs.read((char*)&inodeBmp, sizeof(inodeBmp));
    fs.seekg(sb.blockBmpStartAddr, ios::beg);
    fs.read((char*)&blockBmp, sizeof(blockBmp));

    currDirInodeAddr = rootInodeAddr();
}

void format()
{
    // 1. Zero the whole disk.
    char block[BLOCK_SIZE];
    memset(block, 0, sizeof(block));
    fs.seekp(0, ios::beg);
    for (int i = 0; i < BLOCK_NUM; i++)
        fs.write(block, BLOCK_SIZE);

    // 2. Describe the layout in the superblock.
    sb = SuperBlock{};
    sb.magic               = UFS_MAGIC;
    sb.totalInodeNum       = INODE_NUM;
    sb.totalBlockNum       = BLOCK_NUM;
    sb.freeInodeNum        = INODE_NUM;
    sb.freeBlockNum        = BLOCK_NUM;
    sb.superBlockSize      = sizeof(SuperBlock);
    sb.sbStartAddr         = SB_START_ADDR;            //      0
    sb.inodeBmpStartAddr   = INODE_BMP_START_ADDR;     //  1,024
    sb.blockBmpStartAddr   = BLOCK_BMP_START_ADDR;     //  2,048
    sb.inodeBlockStartAddr = INODE_TABLE_START_ADDR;   // 18,432
    sb.dataBlockStartAddr  = DATA_START_ADDR;          // 149,504

    // 3. Clear both bitmaps.
    memset(inodeBmp, false, sizeof(inodeBmp));
    memset(blockBmp, false, sizeof(blockBmp));

    // 4. Reserve the 146 blocks used by the metadata regions.
    for (int i = 0; i < METADATA_BLOCKS; i++)
    {
        blockBmp[i] = true;
        sb.freeBlockNum--;
    }

    // 5. Create the root directory (inode 0) and write everything out.
    addDir("/", true);
    currDirInodeAddr = rootInodeAddr();
    saveMetadata();
}

// ---------------------------------------------------------------------------
// Writing metadata back to disk
// ---------------------------------------------------------------------------

void updateSuperBlock()
{
    fs.seekp(sb.sbStartAddr, ios::beg);
    fs.write((const char*)&sb, sizeof(SuperBlock));
}

void updateInodeBmp()
{
    fs.seekp(sb.inodeBmpStartAddr, ios::beg);
    fs.write((const char*)&inodeBmp, sizeof(inodeBmp));
}

void updateBlockBmp()
{
    fs.seekp(sb.blockBmpStartAddr, ios::beg);
    fs.write((const char*)&blockBmp, sizeof(blockBmp));
}

void saveMetadata()
{
    updateSuperBlock();
    updateInodeBmp();
    updateBlockBmp();
    fs.flush();
}

// ---------------------------------------------------------------------------
// Allocation: scan the bitmap and take the first free entry
// ---------------------------------------------------------------------------

int ialloc()
{
    for (int i = 0; i < INODE_NUM; i++)
        if (!inodeBmp[i])
        {
            inodeBmp[i] = true;
            sb.freeInodeNum--;
            return sb.inodeBlockStartAddr + i * INODE_SIZE;
        }
    return -1;
}

int balloc()
{
    for (int i = 0; i < BLOCK_NUM; i++)
        if (!blockBmp[i])
        {
            blockBmp[i] = true;
            sb.freeBlockNum--;
            return i * BLOCK_SIZE;   // block i starts at byte i x 1,024
        }
    return -1;
}

void ifree(int inodeAddr)
{
    int index = (inodeAddr - sb.inodeBlockStartAddr) / INODE_SIZE;
    if (inodeBmp[index])
    {
        inodeBmp[index] = false;
        sb.freeInodeNum++;
    }
}

void bfree(int blockAddr)
{
    int index = blockAddr / BLOCK_SIZE;
    if (index >= METADATA_BLOCKS && blockBmp[index])   // never free metadata
    {
        blockBmp[index] = false;
        sb.freeBlockNum++;
    }
}

// ---------------------------------------------------------------------------
// Raw I/O helpers
// ---------------------------------------------------------------------------

inode readInode(int inodeAddr)
{
    inode node;
    fs.seekg(inodeAddr, ios::beg);
    fs.read((char*)&node, sizeof(inode));
    return node;
}

void writeInode(int inodeAddr, const inode& node)
{
    fs.seekp(inodeAddr, ios::beg);
    fs.write((const char*)&node, sizeof(inode));
}

void bclear(int blockAddr)
{
    char block[BLOCK_SIZE];
    memset(block, 0, sizeof(block));
    fs.seekp(blockAddr, ios::beg);
    fs.write(block, BLOCK_SIZE);
}

void bwrite(int blockAddr)
{
    // The shell creates files by size only, so their blocks are filled with
    // random lowercase letters. 'cat' prints this stored content back.
    char block[BLOCK_SIZE];
    for (int i = 0; i < BLOCK_SIZE; i++)
        block[i] = char('a' + rand() % 26);
    fs.seekp(blockAddr, ios::beg);
    fs.write(block, BLOCK_SIZE);
}
