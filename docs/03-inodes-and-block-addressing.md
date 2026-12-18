# 3. Inodes and Block Addressing

> **In this chapter:** what an inode holds, how it records where a file's data lives, the difference between direct and indirect pointers, and how to calculate the largest possible file.

## 3.1 What an inode is

Every file and every directory has exactly one **inode**. It is a fixed-size record, stored in the inode table, that answers every question about the file except its name:

```
                         inode
  +--------------------------------------------------+
  | type        FILE or DIR                          |
  | inodeID     its position in the inode table      |
  | fileSize    size in bytes                        |
  | cntItem     blocks (file) or entries (directory) |
  | createTime  when it was created                  |
  | directBlockAddr[0..9]   where the data is        |
  | indirectBlockAddr       where more data is       |
  +--------------------------------------------------+
```

In the code:

```cpp
struct inode {
    bool           type;                              // TYPE_FILE or TYPE_DIR
    unsigned short inodeID;
    int            fileSize;
    int            cntItem;    // directory: number of entries; file: number of blocks
    time_t         createTime;
    int            directBlockAddr[DIRECT_BLOCK_NUM]; // 10 direct pointers
    int            indirectBlockAddr;                 // 1 single-indirect pointer, or -1
};
```

### Field by field

| Field | Meaning | Example |
|---|---|---|
| `type` | Whether this is a regular file or a directory. It decides how the data blocks are interpreted. | `TYPE_FILE` |
| `inodeID` | The inode's number: its index in the inode table. | `5` |
| `fileSize` | The file's size in bytes. Directories start at 0. | `3072` |
| `cntItem` | For a file, the number of data blocks. For a directory, the number of entries, including `.` and `..`. | `3` |
| `createTime` | A `time_t` timestamp, shown by the `dir` command. | `2026-12-18 18:59:58` |
| `directBlockAddr[10]` | The disk addresses of the first 10 data blocks. Unused slots hold `-1`. | `[addrA, addrB, addrC, -1, ...]` |
| `indirectBlockAddr` | The address of a block that holds further block addresses (section 3.4). | `-1` for small files |

## 3.2 Finding an inode

Because every inode is the same size and they sit in one array, the address of inode number *n* is simple arithmetic:

```
  address of inode n  =  inodeBlockStartAddr + n x INODE_SIZE
                      =  18,432 + n x 128
```

```
  Inode table, starting at byte 18,432
  +-----------+-----------+-----------+-----------+-----+
  |  inode 0  |  inode 1  |  inode 2  |  inode 3  | ... |
  |  (root)   |           |           |           |     |
  +-----------+-----------+-----------+-----------+-----+
  ^           ^           ^           ^
  18,432      18,560      18,688      18,816
```

The program also goes the other way, from an address back to the number:

```cpp
newinode.inodeID = (inodeAddr - sb.inodeBlockStartAddr) / INODE_SIZE;
```

**Example.** An inode at byte 19,072: (19,072 - 18,432) / 128 = 640 / 128 = **inode 5**.

## 3.3 Direct pointers

The simplest way to record where a file lives is to list its blocks. The first 10 blocks of every file are listed directly in the inode:

```
       inode of file2 (3,072 bytes = 3 blocks)
  +-------------------------------+
  | directBlockAddr[0] ---------- |------>  [ data block: bytes 0 to 1,023 ]
  | directBlockAddr[1] ---------- |------>  [ data block: bytes 1,024 to 2,047 ]
  | directBlockAddr[2] ---------- |------>  [ data block: bytes 2,048 to 3,071 ]
  | directBlockAddr[3]   unused   |
  | ...                           |
  | directBlockAddr[9]   unused   |
  | indirectBlockAddr    unused   |
  +-------------------------------+
```

To find byte *b* of a file, divide by the block size: block number = *b* / 1,024 and offset within it = *b* mod 1,024. Byte 2,500 is in block 2, at offset 452.

Ten direct pointers cover files up to **10 x 1 KB = 10 KB**. Reading any of those blocks costs one lookup in the inode and one read of the block.

**Why not just make the array bigger?** Every inode reserves room for all its pointers, used or not. If every inode held 266 pointers, each would be over 1 KB, and the inode table would grow from 128 KB to more than 1 MB, almost all of it empty because most files are small. Direct pointers are cheap for small files; something else is needed for large ones.

## 3.4 The indirect pointer

The solution, used by Unix since the 1970s, is **indirection**. When a file needs more than 10 blocks, one extra block is allocated, and instead of file data it is filled with *more block addresses*. The inode points to that block.

```
        inode
  +---------------------+
  | direct[0..9] -------|---->  blocks 0 to 9 of the file (10 KB)
  |                     |
  | indirect -----------|---->  +------------------+
  +---------------------+       | address of blk 10|---->  [ block 10 ]
                                | address of blk 11|---->  [ block 11 ]
                                | address of blk 12|---->  [ block 12 ]
                                | ...              |
                                | (1 KB = 256      |
                                |  addresses)      |
                                +------------------+
                                   indirect block
```

The indirect block is an ordinary 1 KB data block. Each block address is a 4-byte `int`, so one indirect block holds:

```
  1,024 bytes / 4 bytes per address = 256 addresses
```

### How the code reaches block *n* of a file

```cpp
int getBlockAddr(const inode& node, int n)
{
    // Blocks 0 to 9: the address is stored in the inode itself.
    if (n < DIRECT_BLOCK_NUM)
        return node.directBlockAddr[n];

    // Block 10 and beyond: read the address from the indirect block.
    int k = n - DIRECT_BLOCK_NUM;
    int blockAddr;
    fs.seekg(node.indirectBlockAddr + k * ADDR_SIZE, ios::beg);
    fs.read((char*)&blockAddr, ADDR_SIZE);   // one 4-byte address
    return blockAddr;
}
```

```mermaid
flowchart TD
    Q["Need block n of a file"] --> C{"n < 10 ?"}
    C -- yes --> D["Return directBlockAddr[n]<br/>(no disk read needed)"]
    C -- no --> I["k = n - 10"]
    I --> S["Seek to indirectBlockAddr + 4 x k"]
    S --> R["Read 4 bytes: the block's address<br/>(one extra disk read)"]
```

**Worked example: block 12 of a file.** 12 is not below 10, so k = 12 - 10 = 2. The program seeks to `indirectBlockAddr + 8` and reads the 4 bytes there. That is the address of the file's 13th block.

The cost model is the key insight: small files pay nothing extra, and large files pay one additional read per block beyond the tenth.

## 3.5 How large can a file be?

The capacity of an inode is the number of blocks it can point to, multiplied by the block size:

```
  direct blocks                      10
  blocks reachable via indirect   + 256      (1,024 / 4)
                                  -----
  blocks per file                   266

  266 blocks x 1 KB = 266 KB = 272,384 bytes
```

### The general formula

Real Unix file systems add **double** and **triple** indirect pointers: a block of addresses of blocks of addresses, and one more level beyond that. With *D* direct pointers and *P* = block size / pointer size, the largest file is:

```
  max blocks = D  +  P  +  P^2  +  P^3
               |     |     |       |
            direct single double  triple
```

| Design | Block size | Pointers per block (P) | Max file size |
|---|---|---|---|
| This project: 10 direct + single indirect | 1 KB | 256 | 266 KB |
| Adding a double-indirect pointer | 1 KB | 256 | about 64 MB |
| ext2: 12 direct + single + double + triple | 4 KB | 1,024 | about 4 TB |

Each extra level multiplies capacity by *P* and costs one more disk read for blocks that far into a file.

### Design aside: pointer width

How wide should a block address be? It sets two limits at once:

| Pointer size | Addresses per 1 KB block | Largest addressable disk (1 KB blocks) |
|---|---|---|
| 3 bytes (24 bits) | 341 | 2^24 blocks = 16 GB |
| 4 bytes (32 bits) | 256 | 2^32 blocks = 4 TB |

Narrow pointers fit more addresses in each indirect block; wide pointers can name more blocks on a larger disk. The original design for this project worked through the 3-byte option. The implementation stores addresses as 4-byte `int`s, the natural word size for C++, so its indirect block holds 256 addresses.

## 3.6 A worked example: a 12 KB file

Creating a 12 KB file (`createFile` with size 12):

```
  blocks needed for data:  12,288 / 1,024 = 12

  direct[0] .. direct[9]   ->  10 data blocks
  indirect                 ->   1 block of addresses
                                  entry 0 -> data block 11
                                  entry 1 -> data block 12

  blocks used in total:  10 + 1 + 2 = 13
```

The thirteenth block is the cost of indirection: the indirect block holds no file data, only addresses.

File creation asks for the blocks one at a time with `allocBlock(node, i)`, the mirror image of `getBlockAddr`:

```cpp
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
```

The indirect block is only created when a file actually reaches its eleventh block. Before allocating anything, the program checks that enough blocks are free, using `blocksNeeded()`, which adds 1 for the indirect block whenever a file needs more than 10 data blocks. That is why `createFile` with size 12 reports "13 blocks".

## Check your understanding

1. A file is 9,000 bytes. Does it need its indirect pointer?
2. How many blocks in total does a 20 KB file occupy, including the indirect block?
3. Where does `getBlockAddr` read to find block 15 of a file?

<details>
<summary>Answers</summary>

1. 9,000 / 1,024 rounds up to 9 blocks, which fits in 10 direct pointers. **No.**
2. 20 data blocks: 10 direct, 10 through the indirect block, plus the indirect block itself: **21 blocks**.
3. k = 15 - 10 = 5, so it reads 4 bytes at **`indirectBlockAddr + 20`**.

</details>

---

Previous: [2. Disk layout and the superblock](02-disk-layout-and-superblock.md) · Next: [4. Directories and path resolution](04-directories-and-paths.md)
