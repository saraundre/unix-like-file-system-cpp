# 2. Disk Layout and the Superblock

> **In this chapter:** how the 16 MB disk is divided into regions, what each region is for, exactly where each one sits in bytes, and how the superblock ties it together.

## 2.1 Why divide the disk into regions?

A file system needs to store several kinds of information, each with a different shape:

- one small record describing the whole file system
- a "used or free" flag for every inode
- a "used or free" flag for every block
- one fixed-size record (inode) per file
- the files' actual contents

Putting each kind in its own fixed region means the program can always calculate where something is with simple arithmetic, without searching. If inode number 7 is wanted, its position is *start of inode table + 7 x inode size*. No lookup is needed.

## 2.2 The five regions

<p align="center">
  <img src="images/disk-layout.png" width="620" alt="Disk partition, cylinder group partition and inode space partition">
</p>

The diagram above reads top to bottom. The whole **16 MB file system** is one **cylinder group**, which is divided into five regions. The yellow region, the inode table, is itself an array of inodes, and each inode is divided into the fields shown on the bottom row.

```
  ufs.sys
  +------------+--------------+--------------+-------------------+--------------------+
  | Superblock | Inode bitmap | Block bitmap |    Inode table    |    Data blocks     |
  +------------+--------------+--------------+-------------------+--------------------+
   "the label"   "which inodes  "which blocks   "one record per     "file and folder
                  are taken"     are taken"      file or folder"     contents"
```

| Region | What it stores | Size |
|---|---|---|
| **Superblock** | A description of the whole file system | 1 block |
| **Inode bitmap** | One used/free flag per inode | 1,024 bytes = 1 block |
| **Block bitmap** | One used/free flag per block | 16,384 bytes = 16 blocks |
| **Inode table** | 1,024 inodes of 128 bytes | 131,072 bytes = 128 blocks |
| **Data blocks** | File contents and directory entries | everything else |

## 2.3 The parameters behind the layout

All sizes come from a handful of constants in [`src/config.h`](../src/config.h):

```cpp
constexpr int BLOCK_SIZE = 1024;    // bytes per block
constexpr int BLOCK_NUM  = 16384;   // 16,384 x 1 KB = 16 MB disk
constexpr int INODE_SIZE = 128;     // bytes reserved for each inode
constexpr int INODE_NUM  = 1024;    // maximum number of files and directories

constexpr int DIRECT_BLOCK_NUM = 10;  // direct pointers per inode
constexpr int MAX_NAME_SIZE    = 28;  // name field, including the '\0'
constexpr const char* FILENAME = "ufs.sys";
```

Everything else in `config.h` is derived from these, so changing one constant updates every limit that depends on it.

| Constant | Value | Why this value |
|---|---|---|
| `BLOCK_SIZE` | 1,024 | 1 KB blocks keep waste low for small files (see chapter 1) |
| `BLOCK_NUM` | 16,384 | 16,384 x 1 KB = 16 MB, the required disk size |
| `INODE_SIZE` | 128 | Enough room for every inode field, with space left over; 128 is a common inode size in classic Unix file systems |
| `INODE_NUM` | 1,024 | The maximum number of files plus directories |
| `DIRECT_BLOCK_NUM` | 10 | Direct block pointers per inode (chapter 3) |
| `MAX_NAME_SIZE` | 28 | A 28-byte name field; with the 4-byte inode address a directory entry is exactly 32 bytes (chapter 4) |
| `FILENAME` | `"ufs.sys"` | The disk image file |

## 2.4 The exact byte layout

Every region starts where the previous one ends. Working it out step by step:

```
  Superblock    starts at byte 0
                size: 1 block = 1,024 bytes
                                                         next start: 0 + 1,024 = 1,024

  Inode bitmap  starts at byte 1,024
                size: 1,024 inodes x 1 byte = 1,024 bytes
                                                         next start: 1,024 + 1,024 = 2,048

  Block bitmap  starts at byte 2,048
                size: 16,384 blocks x 1 byte = 16,384 bytes
                                                         next start: 2,048 + 16,384 = 18,432

  Inode table   starts at byte 18,432
                size: 1,024 inodes x 128 bytes = 131,072 bytes

  Data blocks   follow the inode table
```

This is the code in `format()` that computes it:

```cpp
constexpr int SB_START_ADDR          = 0;
constexpr int INODE_BMP_START_ADDR   = SB_START_ADDR + BLOCK_SIZE;            //      1,024
constexpr int BLOCK_BMP_START_ADDR   = INODE_BMP_START_ADDR + INODE_NUM;      //      2,048
constexpr int INODE_TABLE_START_ADDR = BLOCK_BMP_START_ADDR + BLOCK_NUM;      //     18,432
constexpr int DATA_START_ADDR        = INODE_TABLE_START_ADDR + INODE_NUM * INODE_SIZE; // 149,504
constexpr int METADATA_BLOCKS        = DATA_START_ADDR / BLOCK_SIZE;          // 146 blocks
```

Each region starts where the previous one ends. The bitmaps use one byte per flag, so the inode bitmap is `INODE_NUM` bytes and the block bitmap is `BLOCK_NUM` bytes.

### How much space does the metadata cost?

```
  Superblock      1 block
  Inode bitmap    1 block      (1,024 bytes / 1,024)
  Block bitmap   16 blocks     (16,384 bytes / 1,024)
  Inode table   128 blocks     (131,072 bytes / 1,024)
                ----------
                146 blocks  =  146 KB  =  0.9% of the disk
```

`format()` marks these 146 blocks as used in the block bitmap before anything else happens, so they can never be handed out to a file:

```cpp
// 4. Reserve the 146 blocks used by the metadata regions.
for (int i = 0; i < METADATA_BLOCKS; i++)
{
    blockBmp[i] = true;
    sb.freeBlockNum--;
}
```

That leaves 16,384 - 146 = **16,238 blocks** for files and directories.

## 2.5 The superblock

The superblock is the file system's identity card. It is the first thing read when the program starts, and everything else is found through it.

```cpp
struct SuperBlock {
    int magic;                         // UFS_MAGIC on a formatted image

    unsigned short totalInodeNum;      // 1,024
    unsigned short totalBlockNum;      // 16,384
    unsigned short freeInodeNum;       // changes as files are created and deleted
    unsigned short freeBlockNum;       // changes as space is used and freed
    unsigned short superBlockSize;

    int sbStartAddr;                   // 0
    int inodeBmpStartAddr;             // 1,024
    int blockBmpStartAddr;             // 2,048
    int inodeBlockStartAddr;           // 18,432
    int dataBlockStartAddr;            // 149,504
};
```

It holds two kinds of information:

```mermaid
flowchart LR
    SB["Superblock"] --> C["Counts<br/>total and free inodes<br/>total and free blocks"]
    SB --> A["Addresses<br/>where each region starts"]
    C --> U["used by 'sum' and by every<br/>'is there enough space?' check"]
    A --> L["used by every read and write<br/>to find the right region"]
```

**Why store the addresses if they can be calculated?** Because the program reading the disk might not be the program that formatted it. Storing the layout on the disk makes the disk self-describing: a reader only needs to know where the superblock is (byte 0) and can learn everything else from it. The superblock also starts with a **magic number**, `0x55465331`, whose hex digits are the ASCII codes for "UFS1". (On an x86 machine the integer is stored low byte first, so a hex dump of `ufs.sys` shows `31 53 46 55`.) When the program starts, `Load()` reads the superblock and checks this value first. If the file is missing, damaged or belongs to something else, the check fails and the program formats a fresh disk instead of trusting garbage. Real file systems do the same: ext2's magic number is `0xEF53`.

**Why only `unsigned short` for the counts?** An `unsigned short` holds values up to 65,535, which comfortably covers 16,384 blocks and 1,024 inodes while saving space.

The struct needs only a few dozen bytes. The rest of block 0 is left empty, which is normal: giving the superblock a whole block keeps every other region block-aligned.

## 2.6 One byte per flag: a design note

Both bitmaps here use C++ `bool` arrays, which store **one byte per flag**:

```cpp
bool inodeBmp[INODE_NUM];   // 1,024 bytes
bool blockBmp[BLOCK_NUM];   // 16,384 bytes
```

A true bitmap packs **eight flags into each byte**, one per bit:

```
  bool array (this project)           packed bits (e.g. ext2)
  +----+----+----+----+----+----+     +---------------------------+
  | 01 | 01 | 00 | 01 | 00 | 00 |     | 1 1 0 1 0 0 0 0 | ...     |
  +----+----+----+----+----+----+     +---------------------------+
   1 byte per block                    1 bit per block
   16,384 blocks -> 16 KB              16,384 blocks -> 2 KB
```

The byte-per-flag version is simpler to read and write (`blockBmp[i] = true` instead of bit masking) and on a 16 MB disk the cost is only 14 extra blocks. On a 1 TB disk with 1 KB blocks, the same choice would cost a gigabyte, which is why production file systems pack bits.

## 2.7 Worked check against the running program

The `sum` command prints the superblock's counts. In this session the disk holds the root directory, one 2 KB file and two directories:

<p align="center">
  <img src="images/session-sum.png" width="720" alt="Output of the sum command">
</p>

The 151 used blocks can be accounted for exactly:

```
  Metadata (marked at format time)       146
  Root directory's entry block             1
  file1, 2,048 bytes = 2 blocks            2
  dir1's entry block                       1
  dir2's entry block                       1
                                         ---
  Used blocks                            151      matches "151 used"
  Free blocks   16,384 - 151 =         16,233     matches "16,233 free"

  Used inodes: root, file1, dir1, dir2 =   4      matches "4 used"
```

## Check your understanding

1. At what byte does the block bitmap entry for block 100 live?
2. If `INODE_NUM` were raised to 2,048, how many blocks would the metadata use?

<details>
<summary>Answers</summary>

1. The block bitmap starts at byte 2,048 and uses one byte per block, so block 100's flag is at **2,048 + 100 = 2,148**.
2. Superblock 1, inode bitmap 2,048 bytes = 2 blocks, block bitmap 16, inode table 2,048 x 128 = 262,144 bytes = 256 blocks: **275 blocks**.

</details>

---

Previous: [1. What a file system does](01-what-a-file-system-does.md) · Next: [3. Inodes and block addressing](03-inodes-and-block-addressing.md)
