# 5. Free Space Allocation

> **In this chapter:** how the file system knows which inodes and blocks are free, how it chooses one when a file is created, how space is returned when a file is deleted, and the trade-offs between different strategies.

## 5.1 The question

Every time a file or directory is created, the file system must answer two questions instantly:

1. Which inode is free?
2. Which blocks are free?

Getting this wrong is catastrophic. Handing out a block that another file already uses means two files silently overwrite each other. So free space must be tracked precisely, and kept on disk so it survives restarts.

## 5.2 Three classic strategies

| Strategy | How it works | Strength | Weakness |
|---|---|---|---|
| **Bitmap** | One flag per block: used or free | Simple; easy to find runs of free blocks next to each other | Must be scanned to find a free entry |
| **Free list** | Free blocks are chained together, each storing the address of the next | Taking a free block is instant | Hard to find blocks that sit side by side; one damaged link loses the rest of the list |
| **Extents / free-space trees** | Free space recorded as ranges (start, length) in a search tree | Fast for huge disks; good at finding large contiguous areas | Much more complex |

Early Unix used a free list. Most modern file systems, including ext2, ext3 and ext4, use bitmaps, and some (such as XFS and Btrfs) use trees. This project uses **bitmaps** for both inodes and blocks.

## 5.3 The bitmaps in this project

<p align="center">
  <img src="images/inode-bitmap.png" width="620" alt="Inode bitmap above the inode table: each flag corresponds to one inode">
</p>

Each position in the bitmap corresponds to the inode or block at the same position. A `1` (true) means in use; a `0` (false) means free.

```
  Inode bitmap      [ 1 | 1 | 0 | 1 | 0 | 0 | ... ]
                      |   |   |   |
  Inode table       [i0 |i1 |i2 |i3 |i4 |i5 | ... ]
                     used used free used free free

  Block bitmap      [ 1 | 1 | ... | 1 | 1 | 1 | 0 | 0 | ... ]
                      0   1        145 146 147 148 149
                     \___ metadata ___/  \_ files _/  \ free /
```

The bitmaps are held in memory as arrays and copied to the disk image after every change:

```cpp
bool inodeBmp[INODE_NUM];    // in memory, mirrored at inodeBmpStartAddr
bool blockBmp[BLOCK_NUM];    // in memory, mirrored at blockBmpStartAddr
```

## 5.4 Allocating: first fit

The two allocation functions use the simplest possible policy, **first fit**: scan from the start and take the first free entry.

```cpp
int ialloc()                              // allocate an inode
{
    for (int i = 0; i < INODE_NUM; i++)
        if (!inodeBmp[i])                 // first free inode
        {
            inodeBmp[i] = true;           // mark it used
            sb.freeInodeNum--;            // update the superblock count
            return sb.inodeBlockStartAddr + i * INODE_SIZE;   // its disk address
        }
    return -1;                            // none free
}

int balloc()                              // allocate a block
{
    for (int i = 0; i < BLOCK_NUM; i++)
        if (!blockBmp[i])
        {
            blockBmp[i] = true;
            sb.freeBlockNum--;
            return i * BLOCK_SIZE;        // block i starts at byte i x 1,024
        }
    return -1;
}
```

```mermaid
flowchart TD
    S["balloc()"] --> L["i = 0"]
    L --> T{"blockBmp[i] free?"}
    T -- no --> N["i = i + 1"]
    N --> E{"i < 16,384 ?"}
    E -- yes --> T
    E -- no --> F["return -1<br/>(disk full)"]
    T -- yes --> M["blockBmp[i] = true<br/>freeBlockNum--"]
    M --> R["return address of block i"]
```

Each function does three things in one step: it **finds** a free entry, **marks** it used, and **updates the count** in the superblock. Keeping the bitmap and the superblock count in step matters, because the `sum` command and every "enough space?" check rely on the count rather than recounting the bitmap.

### Index to address, and back

The bitmap works in **indexes** (0, 1, 2, ...); the rest of the code works in **byte addresses**. The two are converted like this:

```
  inode:  address = inodeBlockStartAddr + index x 128
          index   = (address - inodeBlockStartAddr) / 128

  block:  address = index x 1,024
          index   = address / 1,024
```

Blocks are numbered from the very start of the disk, metadata included, so block *i* simply starts at byte *i* x 1,024. Block 147, the first one handed out after formatting, starts at byte 150,528.

The deletion code uses the second form to find which bitmap entry to clear:

```cpp
void bfree(int blockAddr)
{
    int index = blockAddr / BLOCK_SIZE;
    if (index >= METADATA_BLOCKS && blockBmp[index])   // never free metadata
    {
        blockBmp[index] = false;
        sb.freeBlockNum++;
    }
}
```

The guard is a small safety net: whatever address it is given, `bfree` will never mark the superblock, a bitmap or the inode table as free, and freeing the same block twice cannot push the free count too high.

### Cost of first fit

| Operation | Cost | On this disk |
|---|---|---|
| Find a free inode | up to 1,024 checks | trivial |
| Find a free block | up to 16,384 checks | trivial |
| Allocate *k* blocks for one file | *k* scans, each starting from 0 | fine for small *k* |

On a disk with billions of blocks a linear scan would be far too slow. Real systems remember where the last search ended, split the bitmap into groups with their own free counts, and read bitmaps a whole machine word at a time, checking 64 blocks per instruction.

## 5.5 Checking before allocating

Allocation is only attempted once the request is known to fit. File creation checks the superblock counts first:

```cpp
int blocks = blocksFor(size);                     // data blocks, rounded up
int needed = blocksNeeded(blocks)                 // + 1 if an indirect block is needed
           + entryBlocksNeeded(readInode(parentAddr));   // + 1 if the parent directory is full
if (sb.freeBlockNum < needed || sb.freeInodeNum == 0)
{
    printError("not enough free space");
    return -1;
}
```

`blocksFor` uses the standard integer trick for **dividing and rounding up**, `(size + BLOCK_SIZE - 1) / BLOCK_SIZE`: a 2,500-byte file gives (2,500 + 1,023) / 1,024 = 3 blocks. The other two terms count the hidden costs: an indirect block for files over 10 blocks, and a new entry block when the parent directory's last block is full.

Checking first means a file is never left half-created because the disk ran out part-way through.

## 5.6 Freeing space

Deleting reverses allocation: the file's inode and every block it used are marked free and the superblock counts go back up.

```mermaid
flowchart LR
    D["deleteFile file2"] --> I["inodeBmp[file2.inodeID] = false<br/>freeInodeNum++"]
    D --> B["for each of file2's blocks:<br/>blockBmp[index] = false<br/>freeBlockNum++"]
    I --> W["write superblock and both bitmaps to disk"]
    B --> W
```

Note what deletion does **not** do: it does not erase the data. The bytes stay in the freed blocks until a later file is given those blocks and overwrites them. This is why deleted files can often be recovered by forensic tools, and why secure deletion overwrites data before freeing it.

## 5.7 Fragmentation

Because first fit always takes the lowest free index, creating and deleting files of different sizes leaves gaps:

```
  1. Create A (2 blocks), B (3 blocks), C (2 blocks):

     [ A | A | B | B | B | C | C | . | . | . | . ]

  2. Delete B:

     [ A | A | . | . | . | C | C | . | . | . | . ]

  3. Create D (5 blocks). First fit fills the gap, then continues after C:

     [ A | A | D | D | D | C | C | D | D | . | . ]
```

File D is now split into two pieces. This is **external fragmentation**: free space and files broken into scattered runs. On a spinning hard disk, reading D now needs an extra seek. On an SSD the cost is much smaller, but bookkeeping still grows.

Because every block of a file is reached through its own pointer (chapter 3), the file system handles fragmented files correctly; fragmentation only costs speed. Production file systems reduce it by reserving space next to a growing file, grouping related files together, and recording files as contiguous **extents** (chapter 8).

## Check your understanding

1. Immediately after `format`, which block index will the first `balloc()` return?
2. A file of 5,000 bytes is requested and 4 blocks are free. What happens?
3. After a file is deleted, is its data still in the disk image?

<details>
<summary>Answers</summary>

1. Indexes 0 to 145 are metadata and 146 holds the root directory's entries, so the first new block is index **147**.
2. 5,000 bytes needs (5,000 + 1,023) / 1,024 = 5 blocks. Only 4 are free, so the program prints **`not enough free space`** and creates nothing.
3. **Yes.** Only the bitmap flags change. The bytes remain until the blocks are reused.

</details>

---

Previous: [4. Directories and path resolution](04-directories-and-paths.md) · Next: [6. Operations, step by step](06-operations-walkthrough.md)
