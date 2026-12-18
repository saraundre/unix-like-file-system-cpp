# 7. Persistence and Consistency

> **In this chapter:** how the file system is stored in `ufs.sys` and loaded again, how random-access file I/O works in C++, and what can go wrong if the program stops in the middle of an operation, along with how real file systems protect against it.

## 7.1 Persistence: surviving a restart

A file system is only useful if its contents are still there next time. Here, everything lives in one file, `ufs.sys`, so the program can be closed and reopened and every file and directory will still be present.

What makes this work is that **every structure has a fixed home in the image** (chapter 2). The program never needs to remember anything between runs except the location of the superblock, which is always byte 0.

## 7.2 Random-access file I/O

A normal text file is read from start to finish. A disk image has to be read and written at **any position, in any order**, like a disk. C++ supports this with `fstream` opened in binary mode:

<p align="center">
  <img src="images/random-access-file.png" width="560" alt="Random access file: the program writes to and reads from a disk file through output and input file streams">
</p>

```cpp
fs.open(FILENAME, ios_base::binary | ios_base::in | ios_base::out);
```

| Flag | Meaning |
|---|---|
| `binary` | Bytes are transferred exactly as they are; no newline translation |
| `in` | Reading allowed |
| `out` | Writing allowed |

Two pairs of operations do all the work:

| Operation | Purpose |
|---|---|
| `seekg(pos)` | Move the **get** (read) position to byte `pos` |
| `read(ptr, n)` | Read `n` bytes into memory at `ptr` |
| `seekp(pos)` | Move the **put** (write) position to byte `pos` |
| `write(ptr, n)` | Write `n` bytes from memory at `ptr` |

Reading an inode from the image is then two lines. This is `readInode()`:

```cpp
inode readInode(int inodeAddr)
{
    inode node;
    fs.seekg(inodeAddr, ios::beg);           // inode 5: byte 18,432 + 5 x 128 = 19,072
    fs.read((char*)&node, sizeof(inode));    // copy it into the struct
    return node;
}
```

```
  ufs.sys
  +---------------------------------------------------------------------+
  | ... | inode 4 | inode 5 | inode 6 | ...                             |
  +---------------------------------------------------------------------+
                  ^
                  seekg(19,072)
                  read(sizeof(inode)) ----->  inode node  (in memory)
```

The struct is copied **as raw bytes**, in the exact layout the compiler gives it in memory. This is fast and simple, and it is what many teaching file systems do. The catch is portability: a different compiler, or a machine with a different byte order, might lay the struct out differently and read the image incorrectly. Production file systems define their on-disk format byte by byte and convert explicitly when reading and writing.

## 7.3 Starting up: `Load()`

```mermaid
flowchart TD
    S["Program starts"] --> O{"Can ufs.sys<br/>be opened?"}
    O -- yes --> R1["Read the superblock from byte 0"]
    R1 --> M{"Magic number<br/>is 0x55465331?"}
    M -- no --> C2
    M -- yes --> R2["Read the inode bitmap<br/>from inodeBmpStartAddr"]
    R2 --> R3["Read the block bitmap<br/>from blockBmpStartAddr"]
    R3 --> R4["Set the working directory to the root"]
    O -- no --> C1["Create an empty ufs.sys"]
    C1 --> C2["format(): build an empty file system"]
    R4 --> L["Enter the command loop"]
    C2 --> L
```

The magic number check protects against a damaged or unrelated file called `ufs.sys`: without it, the program would treat whatever bytes it found as a superblock and bitmaps.

Notice that only the **superblock and the two bitmaps** are loaded into memory. Inodes and directory entries stay on disk and are read only when needed. This is how real file systems behave too: the disk can be far larger than memory, so only the small, frequently-used metadata is kept in RAM.

## 7.4 Keeping memory and disk in step

The bitmaps and superblock exist twice: in memory, where allocation changes them, and on disk, where they must be saved. After every operation the program writes all three back:

```cpp
void saveMetadata()
{
    updateSuperBlock();   // superblock -> byte 0
    updateInodeBmp();     // 1,024-byte inode bitmap -> inodeBmpStartAddr
    updateBlockBmp();     // 16,384-byte block bitmap -> blockBmpStartAddr
    fs.flush();           // push buffered bytes out to the file
}
```

The `flush()` matters. A C++ file stream keeps recent writes in a buffer in memory; flushing hands them to the operating system, so they reach `ufs.sys` even if the program is killed a moment later.

This is a **write-through** policy: the disk copy is updated as soon as the memory copy changes. It costs about 17 KB of writing per operation but means the disk is never far behind. The alternative, **write-back**, delays writes and groups them, which is faster but risks losing more on a crash.

## 7.5 What if the program stops half-way?

Creating a file is not one write. It is a sequence of separate writes to different places (chapter 6.2):

```
  1. data blocks          (file contents, and the indirect block if any)
  2. inode                (in the inode table)
  3. directory entry      (in the parent's block)
  4. parent inode         (cntItem + 1)
  5. superblock           (free counts)
  6. inode bitmap         (inode marked used)
  7. block bitmap         (blocks marked used)
```

If power fails, or the program is killed, between two of these writes, the disk is left **inconsistent**: some structures say one thing and others say another. Working out what each crash point leaves behind is the core of file system reliability:

| Crash after step | State on disk | Consequence |
|---|---|---|
| 1 | Data written, nothing points to it | Harmless: the blocks are still marked free and will be reused |
| 3 | Entry and inode exist, bitmaps say both are free | **Dangerous:** the next `createFile` may be given the same inode and blocks, and two files end up sharing storage |
| 5 | Counts updated, bitmaps not yet | `sum` disagrees with the bitmaps |
| 7 | Everything written | Consistent |

The general lesson: **a crash between dependent writes can leave metadata that contradicts itself**. Two kinds of damage result:

- A **leak**: space marked used that no file points to. It wastes space but loses no data.
- **Corruption**: space marked free that a file does point to. It is far worse, because the space can be handed out twice.

So when writes must happen in some order, the safer order is to mark space **used** before anything points to it. A crash then causes at worst a leak, never corruption.

## 7.6 How real file systems stay consistent

Three approaches have been used, roughly in historical order:

```mermaid
timeline
    title Keeping a file system consistent after a crash
    1970s-1990s : fsck
                : scan the whole disk after a crash and repair it
    1990s : Soft updates
          : order every write so the disk is always repairable
    2000s-now : Journaling
              : write intentions to a log first, then apply them
```

### fsck: check and repair

After an unclean shutdown, a tool called `fsck` (file system check) reads every inode and directory, rebuilds what the bitmaps *should* say, and fixes any disagreement. It works, but it reads all the metadata on the disk, which on a large disk can take hours.

### Journaling: write a plan first

A journaling file system, such as ext3, ext4, NTFS or XFS, keeps a small log called the **journal**. Before changing the real structures, it writes a description of all the changes to the journal and marks it complete:

```
  1. Write to the journal:  "inode 7 used; blocks 200-202 used; entry 'file3' in dir 0"
  2. Write "commit" to the journal
  3. Apply the changes to the real structures
  4. Mark the journal entry as done
```

After a crash, recovery only has to read the journal:

- If the crash happened **before the commit**, the changes are discarded. Nothing was applied, so the disk is consistent.
- If it happened **after the commit**, the changes are replayed from the journal.

Either way the operation is **all or nothing** (atomic), and recovery takes seconds instead of hours.

### Copy-on-write

Newer file systems such as ZFS and Btrfs never overwrite live data. They write changes to new locations and then switch a single pointer to the new version in one write. Because one write is atomic, the disk always holds either the complete old state or the complete new one.

## 7.7 How this applies here

This project writes changes immediately and in a fixed order, which keeps the image consistent during normal use, and the `exit` command closes the file cleanly. It has no journal, so, like the original Unix file systems, it relies on operations completing. Adding a journal would be a natural next step (chapter 8).

## Check your understanding

1. Why does `Load()` not read the whole inode table into memory?
2. Between a leak and corruption, which is worse, and why?
3. In a journaling file system, a crash happens after the journal entry is written but before its commit record. What does recovery do?

<details>
<summary>Answers</summary>

1. The inode table is 128 KB and only a few inodes are needed at a time. Real disks have millions of inodes, far too many for memory, so file systems read inodes on demand.
2. **Corruption.** A leak only wastes space. Corruption lets the same space be allocated twice, so one file's data overwrites another's.
3. The transaction has no commit, so it is **discarded**. None of its changes were applied to the real structures, so the disk is still in its earlier consistent state.

</details>

---

Previous: [6. Operations, step by step](06-operations-walkthrough.md) · Next: [8. From here to real file systems](08-real-file-systems.md)
