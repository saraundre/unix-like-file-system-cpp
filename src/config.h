// config.h
// Geometry of the virtual disk and the limits that follow from it.
// Every size in the file system is derived from the constants below.

#pragma once

// ---------------------------------------------------------------------------
// Disk geometry
// ---------------------------------------------------------------------------

constexpr int BLOCK_SIZE = 1024;    // bytes per block
constexpr int BLOCK_NUM  = 16384;   // 16,384 x 1 KB = 16 MB disk
constexpr int INODE_SIZE = 128;     // bytes reserved for each inode
constexpr int INODE_NUM  = 1024;    // maximum number of files and directories

// ---------------------------------------------------------------------------
// Block addressing
// ---------------------------------------------------------------------------

constexpr int DIRECT_BLOCK_NUM     = 10;                               // direct pointers per inode
constexpr int ADDR_SIZE            = 4;                                // bytes per block address (int)
constexpr int ADDRS_PER_BLOCK      = BLOCK_SIZE / ADDR_SIZE;           // 256 addresses in an indirect block
constexpr int MAX_BLOCKS_PER_INODE = DIRECT_BLOCK_NUM + ADDRS_PER_BLOCK; // 266 blocks
constexpr int MAX_FILE_SIZE        = MAX_BLOCKS_PER_INODE * BLOCK_SIZE;  // 272,384 bytes (266 KB)

// ---------------------------------------------------------------------------
// Directories
// ---------------------------------------------------------------------------

constexpr int MAX_NAME_SIZE     = 28;                                  // name field, including the '\0'
constexpr int DIR_ENTRY_SIZE    = 32;                                  // 28-byte name + 4-byte inode address
constexpr int ENTRIES_PER_BLOCK = BLOCK_SIZE / DIR_ENTRY_SIZE;         // 32 entries per block
constexpr int MAX_DIR_NUM       = MAX_BLOCKS_PER_INODE * ENTRIES_PER_BLOCK; // 8,512 entries

// ---------------------------------------------------------------------------
// On-disk layout (byte offsets inside the disk image)
//
//   | Superblock | Inode bitmap | Block bitmap | Inode table | Data blocks |
// ---------------------------------------------------------------------------

constexpr int SB_START_ADDR          = 0;
constexpr int INODE_BMP_START_ADDR   = SB_START_ADDR + BLOCK_SIZE;            //      1,024
constexpr int BLOCK_BMP_START_ADDR   = INODE_BMP_START_ADDR + INODE_NUM;      //      2,048
constexpr int INODE_TABLE_START_ADDR = BLOCK_BMP_START_ADDR + BLOCK_NUM;      //     18,432
constexpr int DATA_START_ADDR        = INODE_TABLE_START_ADDR + INODE_NUM * INODE_SIZE; // 149,504
constexpr int METADATA_BLOCKS        = DATA_START_ADDR / BLOCK_SIZE;          // 146 blocks

// ---------------------------------------------------------------------------
// Miscellaneous
// ---------------------------------------------------------------------------

constexpr const char* FILENAME = "ufs.sys";   // the disk image
constexpr int UFS_MAGIC = 0x55465331;         // "UFS1": identifies a valid image

constexpr bool TYPE_FILE = false;             // inode.type values
constexpr bool TYPE_DIR  = true;

static_assert(BLOCK_SIZE % DIR_ENTRY_SIZE == 0, "directory entries must not straddle blocks");
static_assert(DATA_START_ADDR % BLOCK_SIZE == 0, "metadata must end on a block boundary");
