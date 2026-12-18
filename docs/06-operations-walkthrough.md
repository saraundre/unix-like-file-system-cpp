# 6. Operations, Step by Step

> **In this chapter:** what happens inside the disk image for every command in the shell, followed by a full session traced block by block.

This chapter brings chapters 2 to 5 together. For each command, it shows which structures are read, which are changed, and in what order.

## 6.1 The shell loop

When the program starts it prints a banner, loads (or creates) the disk image, and then repeats one loop forever:

```mermaid
flowchart TD
    A["Start"] --> B["Print banner"]
    B --> C["Load(): open ufs.sys<br/>or create and format it"]
    C --> D["Open ufs.sys"]
    D --> E["Print prompt: current path, e.g. /dir1/>"]
    E --> F["Read a command"]
    F --> G{"Which command?"}
    G --> H["Ask for its parameters<br/>(name, size, path)"]
    H --> I["Call the matching function"]
    I --> J{"Succeeded?"}
    J -- yes --> K["Print a success message"]
    J -- no --> L["The function has already<br/>printed the error"]
    K --> D
    L --> D
    G -- exit --> X["Close ufs.sys and quit"]
```

Each command prompts for what it needs, for example:

```
/> createFile
Enter File Name: file1
Enter File Size (in KB): 2
File Created Successfully
```

A global flag, `output`, records whether the last operation succeeded, so the loop knows whether to print the success message.

## 6.2 createFile

**What the user sees:** a name and a size in KB; the file appears in `dir`.

**What happens:**

```mermaid
flowchart TD
    S["createFile name, size"] --> P{"Parent directory<br/>found?"}
    P -- no --> E1["path error"]
    P -- yes --> N{"Name under 28 chars?"}
    N -- no --> E2["name is too long"]
    N -- yes --> Z{"Size within limit?"}
    Z -- no --> E3["file is too large"]
    Z -- yes --> V{"Valid characters?"}
    V -- no --> E4["name is not valid"]
    V -- yes --> U{"Name unused<br/>in parent?"}
    U -- no --> E5["has the same name"]
    U -- yes --> DL{"Parent below its<br/>entry limit?"}
    DL -- no --> E7["up to limit of DIR_NUM"]
    DL -- yes --> SP{"Enough free blocks<br/>and an inode?"}
    SP -- no --> E6["no enough space"]
    SP -- yes --> OK["Allocate and write"]
```

All checks run **before** anything is allocated, so a failed request changes nothing on disk.

Once every check has passed:

| Step | Structure changed | Function |
|---|---|---|
| 1 | Take the first free inode | `ialloc()` |
| 2 | Fill in the inode: type `FILE`, size, block count, time, ID | in `addFile()` |
| 3 | Take one block per KB; past 10 blocks, also take an indirect block (chapter 3) | `balloc()` |
| 4 | Fill each data block with generated test content | `bwrite()` |
| 5 | Write the inode into the inode table | `fs.write` |
| 6 | Append a `DirItem` with the name and inode address to the parent directory | in `addFile()` |
| 7 | Increase the parent's `cntItem` and write the parent inode back | `fs.write` |
| 8 | Write the superblock, block bitmap and inode bitmap to disk | `updateSuperBlock()`, `updateBlockBmp()`, `updateInodeBmp()` |

```
  Before: createFile file2, 3 KB                    After

  root dir block                                    root dir block
  [ .. | . | file1 |       ]                        [ .. | . | file1 | file2 ]
                                                                         |
  inode bitmap  [1|1|0|0|...]                       inode bitmap  [1|1|1|0|...]
                                                                       |
  block bitmap  ...[1|1|1|0|0|0|0]                  block bitmap  ...[1|1|1|1|1|1|0]
                                                                          \__ 3 new __/
  superblock    free blocks: N                      superblock    free blocks: N - 3
                free inodes: M                                    free inodes: M - 1
```

The sizes the user types are in KB; the program multiplies by 1,024 before calling `addFile()`, so `fileSize` is stored in bytes.

## 6.3 deleteFile

| Step | What happens |
|---|---|
| 1 | Resolve the path to the file's inode (chapter 4). If not found: `path error`. |
| 2 | Find the file's entry in its parent directory and remove it; the parent's `cntItem` goes down by one. |
| 3 | Clear the file's flag in the inode bitmap and increase `freeInodeNum`. |
| 4 | For every data block, and the indirect block if there is one, clear its flag in the block bitmap and increase `freeBlockNum`. |
| 5 | Write the superblock and bitmaps back to disk. |

The data itself is not erased (chapter 5.6).

## 6.4 createDir

Very similar to `createFile`, with three differences:

1. The new inode's type is `DIR`, its `fileSize` is 0 and its `cntItem` starts at **2**.
2. Exactly one block is allocated, and it immediately receives the `..` and `.` entries (chapter 4.2).
3. Directory names may contain only letters and digits.

```
  createDir dir1, from the root

  new inode (dir1)                    new block for dir1
  +-------------------+               +---------------------+--------------------+
  | type: DIR         |               | "..": root's inode  | ".": dir1's inode  |
  | cntItem: 2        |   ------->    +---------------------+--------------------+
  | direct[0] --------+
  +-------------------+

  root directory gains an entry:  [ .. | . | ... | dir1 ]
```

If the parent's current entry block is full (its next entry index is a multiple of 32), a new block is allocated for the parent first.

## 6.5 deleteDir

| Step | What happens |
|---|---|
| 1 | Resolve the path. If not found: `path error`. |
| 2 | If it is the current working directory: `can't delete the current working path`. |
| 3 | Remove its entry from the parent and decrease the parent's `cntItem`. |
| 4 | Free its inode and the blocks holding its entries. |
| 5 | Write the superblock and bitmaps back. |

## 6.6 changeDir and the prompt

`changeDir` resolves the path and, if found, stores the target's inode address in `currDirInodeAddr`. The next prompt shows the new location, built by `pwd()`:

```
/> changeDir
Enter New Directory Path: dir2
Directory Changed Successfully

/dir2/>
```

`changeDir` with `/` returns to the root.

## 6.7 dir

`dir` lists the working directory. For each entry after `.` and `..`, it reads the entry's inode and prints the name, the type, the size and the creation time:

```
/> dir
        File Name       Type    File Size       Date/Time
        file1           FILE    2048B           Tuesday, 17/05/22 03:46:21
        dir1            DIR     0B              Tuesday, 17/05/22 03:46:00
        dir2            DIR     0B              Tuesday, 17/05/22 03:59:12
```

This is the inode at work: everything in that table except the name comes from the inode; the name comes from the directory entry.

## 6.8 cp

`cp` copies a file in four steps:

```mermaid
flowchart LR
    A["Resolve source<br/>(path error if missing)"] --> B["If the destination exists,<br/>delete it"]
    B --> C["createFile at the destination<br/>with the source's size"]
    C --> D["For each block i:<br/>read source block i,<br/>write it to destination block i"]
```

Copying works **block by block** through `getBlockAddr()` (chapter 3), so it works the same for small files and for files that use the indirect block. The destination gets its own new inode and blocks: the two files are fully independent afterwards.

## 6.9 sum

`sum` reads the four counts from the superblock and prints them, with used = total - free:

```
| Total block number: 16384 |
| Free blocks: 16233        |
| Used blocks: 151          |
| Total inode number: 1024  |
| Free inodes: 1020         |
| Used inodes: 4            |
```

No scanning is needed, because every allocation and every free keeps the counts up to date (chapter 5.4).

## 6.10 format

`format` resets the disk to empty:

1. Write 16,384 zero-filled blocks over the whole image.
2. Set the superblock's totals, free counts and region addresses.
3. Clear both bitmaps.
4. Mark the 146 metadata blocks as used.
5. Create the root directory with `addDir("/", true)`: inode 0, one block, `..` and `.` both pointing at itself.
6. Write the superblock and bitmaps.

`format` also runs automatically the first time the program starts, when `ufs.sys` does not yet exist.

## 6.11 A full session, traced

This traces the state of the disk through a real session. Each row shows the counts **after** the command.

| # | Command | Inodes used | Blocks used | What changed |
|---|---|---|---|---|
| 0 | `format` | 1 | 147 | 146 metadata blocks, plus root's inode and entry block |
| 1 | `createFile file1`, 2 KB | 2 | 149 | inode for file1, 2 data blocks |
| 2 | `createDir dir1` | 3 | 150 | inode and entry block for dir1 |
| 3 | `createDir dir2` | 4 | 151 | inode and entry block for dir2 |
| 4 | `createDir dir3` | 5 | 152 | inode and entry block for dir3 |
| 5 | `deleteDir dir3` | 4 | 151 | dir3's inode and block returned |
| 6 | `sum` | 4 | 151 | nothing; it only reports |

The screenshots below are from this kind of session. The final `sum` output matches row 6 exactly.

<p align="center">
  <img src="images/create-files.png" width="420" alt="Creating and listing files">
  <img src="images/create-dirs.png" width="420" alt="Creating directories">
</p>

## Check your understanding

1. Starting from a freshly formatted disk, what does `sum` report as used blocks after `createFile a` with size 12?
2. Why does `cp` delete an existing destination before copying?

<details>
<summary>Answers</summary>

1. 147 after format, plus 12 data blocks and 1 indirect block: **160**.
2. The destination may be a different size from the source. Deleting it frees its blocks, and recreating it at the source's size gives exactly the right number of blocks.

</details>

---

Previous: [5. Free space allocation](05-free-space-allocation.md) · Next: [7. Persistence and consistency](07-persistence-and-consistency.md)
