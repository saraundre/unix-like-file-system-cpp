# 6. Operations, Step by Step

> **In this chapter:** what happens inside the disk image for every command in the shell, followed by a full session traced block by block.

This chapter brings chapters 2 to 5 together. For each command, it shows which structures are read, which are changed, and in what order.

## 6.1 The shell loop

When the program starts it prints a banner, loads (or creates) the disk image once, and then repeats one loop until `exit`:

```mermaid
flowchart TD
    A["Start"] --> B["Print banner"]
    B --> C["Load(): open ufs.sys,<br/>check its magic number,<br/>or create and format it"]
    C --> E["Print prompt: current path,<br/>e.g. ufs:/dir1/>"]
    E --> F["Read a command"]
    F --> G{"Which command?"}
    G --> H["Ask for its parameters<br/>(name, size, path)"]
    H --> I["Call the matching function"]
    I --> K["The function prints<br/>its own result or error"]
    K --> E
    G -- "exit, or end of input" --> X["Close ufs.sys and quit"]
```

Each command prompts for what it needs, for example:

```
ufs:/> createFile

  File name: file1
  Size in KB: 2
  Created file 'file1' (2.0 KB, 2 blocks)
```

Every function reports its own outcome: a success line saying what changed, or a line starting `Error:` saying why nothing changed. `help` lists the commands:

<p align="center">
  <img src="images/session-help.png" width="640" alt="The help command listing every command">
</p>

## 6.2 createFile

**What the user sees:** a name and a size in KB; the file appears in `dir`.

**What happens:**

```mermaid
flowchart TD
    S["createFile name, size"] --> Z0{"Size a whole number<br/>of KB, at most 266?"}
    Z0 -- no --> E0["size must be a whole number of KB<br/>or file is too large"]
    Z0 -- yes --> P{"Parent directory<br/>found?"}
    P -- no --> E1["path not found"]
    P -- yes --> N{"Name under 28 chars?"}
    N -- no --> E2["name is too long"]
    N -- yes --> V{"Valid characters?"}
    V -- no --> E4["invalid name"]
    V -- yes --> U{"Name unused<br/>in parent?"}
    U -- no --> E5["'name' already exists"]
    U -- yes --> DL{"Parent below its<br/>entry limit?"}
    DL -- no --> E7["directory is full"]
    DL -- yes --> SP{"Enough free blocks<br/>and an inode?"}
    SP -- no --> E6["not enough free space"]
    SP -- yes --> OK["Allocate and write"]
```

All checks run **before** anything is allocated, so a failed request changes nothing on disk. Here several of them are triggered on purpose:

<p align="center">
  <img src="images/session-errors.png" width="640" alt="Error messages for invalid requests">
</p>

Once every check has passed:

| Step | Structure changed | Function |
|---|---|---|
| 1 | Take the first free inode | `ialloc()` |
| 2 | Fill in the inode: type `TYPE_FILE`, size, block count, time, ID | `newInode()` |
| 3 | Take one block per KB; past 10 blocks, also take an indirect block (chapter 3) | `allocBlock()` |
| 4 | Fill each data block with generated text, so `cat` has something to show | `bwrite()` |
| 5 | Write the inode into the inode table | `writeInode()` |
| 6 | Append a `DirItem` with the name and inode address to the parent directory, growing it by a block if its last block is full | `addEntry()` |
| 7 | Write the superblock, block bitmap and inode bitmap to disk | `saveMetadata()` |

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
| 1 | Find the parent directory and the file's entry in it (chapter 4). If not found: `path not found`. If the name belongs to a directory: `'name' is a directory; use deleteDir`. |
| 2 | For every data block, and the indirect block if there is one, clear its flag in the block bitmap and increase `freeBlockNum`. |
| 3 | Clear the file's flag in the inode bitmap and increase `freeInodeNum`. |
| 4 | Remove the entry from the parent: the last entry moves into its slot and `cntItem` goes down by one (chapter 4.3). |
| 5 | Write the superblock and bitmaps back to disk. |

The program reports how many blocks were freed, for example `Deleted file 'big' and freed 13 blocks` for a 12 KB file. The data itself is not erased (chapter 5.6).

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
| 1 | Resolve the path. If not found: `path not found`. |
| 2 | Refuse the root (`cannot delete the root directory`) and anything that is not a directory (`not a directory; use deleteFile`). |
| 3 | Refuse the working directory and every directory above it: `cannot delete the current directory or one of its parents`. |
| 4 | Refuse a directory that still holds anything besides `.` and `..`: `directory is not empty`. |
| 5 | Free the blocks holding its entries, then its inode. |
| 6 | Remove its entry from the parent and write the superblock and bitmaps back. |

Step 4 is the important one. If a directory with contents were deleted, the files inside would keep their inodes and blocks, but no directory entry would lead to them any more. They would be **orphans**: space marked as used that no path can reach. Unix's `rmdir` has the same rule, and `fsck` exists partly to find orphans left behind by crashes (chapter 7).

## 6.6 changeDir and the prompt

`changeDir` resolves the path and, if found, stores the target's inode address in `currDirInodeAddr`. The next prompt shows the new location, built by `pwd()`:

```
ufs:/> changeDir

  Directory path: dir2
  Now in /dir2/

ufs:/dir2/>
```

`changeDir` with `/` returns to the root, and `..` goes up one level. Paths can be combined freely, as in this session:

<p align="center">
  <img src="images/session-paths.png" width="640" alt="Moving between directories with relative and absolute paths, then copying a file">
</p>

## 6.7 dir

`dir` lists the working directory. For each entry after `.` and `..`, it reads the entry's inode and prints the name, the type, the size and the creation time:

```
ufs:/> dir

  Name                        Type   Size       Created
  --------------------------- ------ ---------- -------------------
  file1                       FILE   2.0 KB     2026-12-18 18:59:58
  dir1                        DIR    0 B        2026-12-18 18:59:58
  dir2                        DIR    0 B        2026-12-18 18:59:58

  1 file, 2 directories
```

This is the inode at work: everything in that table except the name comes from the inode; the name comes from the directory entry. For a directory, the size shown is the total size of the files inside it, found by walking its subtree.

## 6.8 cat

`cat` prints a file's contents. It reads the file block by block through `getBlockAddr()` and stops after exactly `fileSize` bytes, so the unused tail of the last block is never shown:

```cpp
for (int b = 0; remaining > 0; b++)
{
    fs.seekg(getBlockAddr(node, b), ios::beg);
    fs.read(block, BLOCK_SIZE);
    int count = remaining < BLOCK_SIZE ? remaining : BLOCK_SIZE;
    ... print count characters, 64 per line
    remaining -= count;
}
```

The shell has no editor, so `createFile` fills new files with generated text. `cat` shows that text back, which proves the bytes really are stored on the disk image and survive a restart.

<p align="center">
  <img src="images/session-cat.png" width="640" alt="Printing a file's contents with cat">
</p>

## 6.9 cp

`cp` copies a file in four steps:

```mermaid
flowchart LR
    A["Resolve source<br/>(source not found if missing)"] --> B["If the destination exists,<br/>delete it"]
    B --> C["createFile at the destination<br/>with the source's size"]
    C --> D["For each block i:<br/>read source block i,<br/>write it to destination block i"]
```

Copying works **block by block** through `getBlockAddr()` (chapter 3), so it works the same for small files and for files that use the indirect block. The destination gets its own new inode and blocks: the two files are fully independent afterwards. `cp` refuses to copy a directory, to overwrite a directory, or to copy a file onto itself, which would otherwise delete the source before reading it.

## 6.10 sum

`sum` reads the four counts from the superblock and prints them, with used = total - free:

```
  Disk usage
  ------------------------------------------------------------------------------
  Blocks  [#.............................]   0.9%   151 used, 16,233 free of 16,384
  Inodes  [#.............................]   0.4%   4 used, 1,020 free of 1,024
  ------------------------------------------------------------------------------
  146 blocks hold metadata (superblock, bitmaps, inode table).
```

No scanning is needed, because every allocation and every free keeps the counts up to date (chapter 5.4).

## 6.11 format

`format` asks for confirmation (`Erase everything on the disk? (y/n)`), then resets the disk to empty:

1. Write 16,384 zero-filled blocks over the whole image.
2. Set the superblock's magic number, totals, free counts and region addresses.
3. Clear both bitmaps.
4. Mark the 146 metadata blocks as used.
5. Create the root directory with `addDir("/", true)`: inode 0, one block, `..` and `.` both pointing at itself.
6. Write the superblock and bitmaps.

`format` also runs automatically the first time the program starts, when `ufs.sys` does not yet exist, and whenever the file fails the magic number check.

## 6.12 A full session, traced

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
  <img src="images/session-files.png" width="640" alt="Creating a file and directories, then listing them">
</p>

<p align="center">
  <img src="images/session-sum.png" width="720" alt="The sum command reporting 151 used blocks and 4 used inodes">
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
