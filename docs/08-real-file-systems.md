# 8. From Here to Real File Systems

> **In this chapter:** how the ideas in this project developed into the file systems used today, what each generation added, and how this implementation could be extended.

Every structure in this project, the superblock, inodes, bitmaps and directory entries, is still at the heart of Linux file systems today. What changed over fifty years is mostly scale, speed and safety.

## 8.1 A short history

```mermaid
timeline
    title The Unix file system family
    1970s : Unix V6 and V7 file system
          : superblock, inodes, free list, 512-byte blocks
    1984 : Fast File System (BSD 4.2)
         : cylinder groups, larger blocks, bitmaps
    1993 : ext2 (Linux)
         : block groups, bitmaps, 12 direct pointers
    2001 : ext3
         : adds a journal to ext2
    2008 : ext4
         : extents, 48-bit block numbers, faster checks
```

## 8.2 The original Unix file system

The Unix file systems of the 1970s had the same shape as this project:

```
  | Boot block | Superblock | Inode list | Data blocks |
```

By Version 7 Unix (1979), each inode had 13 block addresses: 10 direct, then one single-, one double- and one triple-indirect. Blocks were 512 bytes. Free blocks were kept in a **free list** rather than a bitmap.

Its weakness was performance. All inodes sat at the start of the disk and all data after them, so reading a file meant moving the disk head back and forth between the inode region and a data block that could be anywhere. As disks grew, this seeking dominated, and the file system used only a small fraction of the disk's speed.

## 8.3 The Fast File System: cylinder groups

In 1984 Marshall Kirk McKusick and colleagues at Berkeley redesigned the layout for BSD 4.2. The key idea was to cut the disk into **cylinder groups**, each a small file system of its own:

```
  Original layout:
  | SB | all inodes .......... | all data ....................................... |
         ^ head travels back and forth across the whole disk ^

  Fast File System:
  | group 0                  | group 1                  | group 2                  |
  | SB | bmaps | inodes | data | SB | bmaps | inodes | data | SB | bmaps | inodes | data |
                ^ inodes sit next to their data ^
```

The file system then places a file's inode and data blocks **in the same group**, and keeps files from the same directory together. Related data sits close on the disk, so seeks are short.

FFS also introduced larger blocks (4 KB or 8 KB) split into **fragments** for small files, which gained speed without the internal fragmentation of large blocks, and replaced the free list with **bitmaps**.

This project's layout is exactly one cylinder group, which is the right choice for a 16 MB disk. The disk layout diagram in chapter 2 uses the same term.

## 8.4 ext2, ext3 and ext4

Linux's main file system family took the FFS design and kept extending it.

**ext2 (1993)** uses **block groups**, the same idea as cylinder groups, each with its own block bitmap, inode bitmap and inode table. Its inodes have 12 direct pointers plus single, double and triple indirect. Bitmaps use one bit per block and are exactly one block long, so a group with 4 KB blocks covers 32,768 blocks (128 MB).

**ext3 (2001)** added a **journal** (chapter 7.6). After a crash, it replays the journal in seconds instead of running a full `fsck`.

**ext4 (2008)** replaced block pointers with **extents** for most files. Instead of one pointer per block, an extent records a range: "starting at block 10,000, 2,048 blocks long".

```
  Block pointers (this project, ext2):     Extents (ext4):

  inode                                     inode
  [ 5000 ]                                  [ start 5000, length 2048 ]
  [ 5001 ]
  [ 5002 ]                                  one entry describes 2,048 blocks
  ...      one entry per block
  [ 7047 ]
```

A large file stored contiguously needs a single extent instead of thousands of pointers. ext4 also uses 48-bit block numbers, supporting volumes of up to 1 exabyte.

## 8.5 Side by side

| Feature | This project | Original Unix | FFS | ext2 | ext4 |
|---|---|---|---|---|---|
| Block size | 1 KB | 512 B | 4 or 8 KB + fragments | 1 to 4 KB | 4 KB typical |
| Layout | 1 group | 1 region | cylinder groups | block groups | block groups (flexible) |
| Free space | byte-per-entry bitmaps | free list | bitmaps | bit bitmaps | bit bitmaps |
| Inode pointers | 10 direct + single | 10 direct + single, double, triple | 12 direct + 3 indirect | 12 direct + 3 indirect | extent tree |
| Directories | linear list of 32-byte entries | linear list of 16-byte entries | linear, variable length | linear, variable length | hashed tree for large directories |
| Crash safety | operations complete in order | fsck | fsck | fsck | journal |

## 8.6 Ways to extend this project

Each extension below teaches one more idea from real systems.

| Extension | What it involves | What it teaches |
|---|---|---|
| **Writing real content** | A command that stores text typed by the user, instead of generated text; `cat` already reads it back | The write path through `allocBlock()`, and growing a file that already exists |
| **Double-indirect pointer** | One more inode field; a block of addresses of address blocks | Multi-level indexing; files up to about 64 MB |
| **Packed bitmaps** | One bit per entry using shifts and masks | Bit manipulation; 8x smaller bitmaps |
| **Next-fit allocation** | Remember where the last search ended | Allocation policy and locality |
| **Permissions and owners** | New inode fields, checks on every operation | Access control in the inode |
| **Hard links** | A link count in the inode; free only when it reaches 0 | Why names live outside inodes |
| **A journal** | A log region; write, commit, apply, clear | Crash consistency (chapter 7) |
| **Block groups** | Several groups, each with its own bitmaps and inodes | The FFS and ext2 layout |

## 8.7 Further reading

- **Operating Systems: Three Easy Pieces**, Remzi and Andrea Arpaci-Dusseau. The chapters *File System Implementation*, *Locality and the Fast File System*, and *Crash Consistency: FSCK and Journaling* follow the same path as this guide. Free online.
- **A Fast File System for UNIX**, McKusick, Joy, Leffler and Fabry, ACM Transactions on Computer Systems, 1984. The original cylinder-group paper.
- **The Design of the UNIX Operating System**, Maurice J. Bach, 1986. Chapters 4 and 5 describe the classic inode, directory and namei algorithms.
- **The Second Extended File System: Internal Layout**, Dave Poirier. A byte-level description of ext2.

---

Previous: [7. Persistence and consistency](07-persistence-and-consistency.md) · Back to the [guide index](README.md)
