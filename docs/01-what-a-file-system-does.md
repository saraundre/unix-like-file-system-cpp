# 1. What a File System Does

> **In this chapter:** why file systems exist, what blocks are, the difference between data and metadata, and the Unix ideas this project is built on.

## 1.1 Start with the problem

Imagine a notebook with 16 million numbered boxes, each holding one character. You can write in any box or read any box by its number. That is all a storage device offers: a long, numbered array of bytes.

```
 byte:   0    1    2    3    4    5    6    7    8    9   10   11  ...  16,777,215
       +----+----+----+----+----+----+----+----+----+----+----+----+     +----+
       | 48 | 65 | 6C | 6C | 6F | 00 | 00 | 9A | 1F | 00 | 00 | 00 | ... | 00 |
       +----+----+----+----+----+----+----+----+----+----+----+----+     +----+
```

The device has no idea what a "file" is. It cannot tell you where `report.txt` starts, how long it is, or which boxes are still empty.

People want something very different: named files, folders inside folders, files that grow, and the certainty that saving one document will never overwrite another. A **file system** is the layer that turns the numbered array into that experience.

```mermaid
flowchart TB
    U["You: 'open /dir1/file1'"] --> FS
    subgraph FS["File system"]
        N["Naming: which bytes is file1?"]
        A["Allocation: where is free space?"]
        O["Organisation: what is inside dir1?"]
        P["Persistence: keep it all on the device"]
    end
    FS --> D[("Storage device: numbered bytes only")]
```

A file system has to answer four questions:

| Question | Example |
|---|---|
| **Naming** | Which bytes does `/dir1/file1` refer to? |
| **Allocation** | A file grows by 3 KB. Where does the new data go, and how do we know that space is free? |
| **Organisation** | How are files grouped into directories, and directories into a tree? |
| **Persistence** | How is all of this written to the device itself, so it is still there after the program closes? |

## 1.2 Blocks: the unit of storage

Tracking every single byte would be slow and would need enormous bookkeeping. Instead, file systems cut the device into equal-sized pieces called **blocks**, and only ever hand out whole blocks.

Think of a car park. Cars do not get "3.7 metres of tarmac"; they get one numbered space each. Blocks are the numbered spaces.

```
  The 16 MB disk in this project, seen as blocks of 1,024 bytes:

  +---------+---------+---------+---------+---------+-----+-------------+
  | block 0 | block 1 | block 2 | block 3 | block 4 | ... | block 16383 |
  +---------+---------+---------+---------+---------+-----+-------------+
    1 KB      1 KB      1 KB      1 KB      1 KB             1 KB

  16,384 blocks x 1,024 bytes = 16,777,216 bytes = 16 MB
```

A file always occupies a **whole number of blocks**, even if it does not fill the last one:

```
  A 2,500-byte file in 1 KB blocks:

  +------------------+------------------+------------------+
  |##################|##################|#########.........|
  +------------------+------------------+------------------+
     1,024 bytes        1,024 bytes        452 used, 572 empty

  3 blocks used, 572 bytes wasted   <- internal fragmentation
```

The wasted space at the end of a file's last block is called **internal fragmentation**. On average each file wastes half a block.

### Choosing a block size

| Smaller blocks (e.g. 512 B) | Larger blocks (e.g. 8 KB) |
|---|---|
| Less waste per file | More waste per file |
| Many more blocks to track | Fewer blocks to track |
| A big file needs many separate reads | A big file needs fewer, larger reads |

This project uses **1 KB blocks**, which suits a small disk full of small files. Modern systems on large disks usually choose 4 KB.

## 1.3 Data and metadata

Everything stored on the disk is one of two things:

```mermaid
flowchart LR
    S["Everything on the disk"] --> D["Data: what users wrote<br/>(file contents)"]
    S --> M["Metadata: information about the data"]
    M --> M1["file sizes and timestamps"]
    M --> M2["which blocks hold each file"]
    M --> M3["file and folder names"]
    M --> M4["which blocks are free"]
```

A library is a good comparison. The books are the **data**. The catalogue, the shelf labels and the record of which shelves are empty are the **metadata**. Without the catalogue the books are still there, but nobody can find anything.

Designing a file system is mostly designing its metadata: how to lay it out so that finding, growing and deleting files is fast, and so that the metadata itself is never damaged.

## 1.4 The Unix model

Unix was created at Bell Labs in 1969, and its way of organising files has been copied by almost every operating system since. This project follows it closely.

**1. A file is just a sequence of bytes.** The file system does not care whether those bytes are text, a photo or a program.

**2. Every file is described by an inode.** An inode ("index node") is a small fixed-size record that holds all of a file's metadata: its type, size, creation time and the list of blocks that store it. Each file has exactly one inode.

**3. Names live in directories, not in inodes.** A directory is a special file whose contents are a list of `(name, inode)` pairs.

```
   Directory "dir1"                     Inode table
  +------------+---------+            +-------------------------+
  | name       | inode   |            | inode 5: FILE, 2,048 B,  |
  +------------+---------+     +----> |   blocks 150, 151        |
  | ..         |   0     |     |      +-------------------------+
  | .          |   3     |     |      | inode 6: FILE, 3,072 B,  |
  | file1      |   5   --+-----+  +-> |   blocks 152, 153, 154   |
  | file2      |   6   --+--------+   +-------------------------+
  +------------+---------+
```

Keeping the name outside the inode is a powerful idea. Renaming a file only rewrites one directory entry; the inode and the data never move.

**4. Directories form a tree rooted at `/`.** Every directory contains two special entries: `.` (itself) and `..` (its parent). They let a program move up the tree without knowing where it is.

```mermaid
flowchart TB
    R["/ (root)"] --> D1["dir1"]
    R --> D2["dir2"]
    R --> F1["file1"]
    D1 --> F2["file2"]
    D1 --> F3["file3"]
```

**5. Free space is tracked explicitly.** The file system keeps its own record of which blocks and inodes are free, so it never has to search through file contents to find space.

## 1.5 A file system that runs as a program

A real file system lives inside the operating system kernel and talks to a physical disk. This project runs as an ordinary C++ program and uses a normal file, **`ufs.sys`**, as its disk.

```mermaid
flowchart LR
    subgraph Real["A real file system"]
        K["Kernel file system code"] --> HW[("Physical disk")]
    end
    subgraph This["This project"]
        P["OS_UnixFS.cpp"] -->|"seekg / seekp<br/>read / write"| IMG[("ufs.sys<br/>16 MB file")]
    end
```

The program moves to an exact byte position in `ufs.sys` with `seekg` (for reading) or `seekp` (for writing), then reads or writes a block or a struct. That is exactly what a kernel does with disk sectors. The difference is that the "disk" can be inspected, copied and thrown away safely, which makes every structure visible.

## Check your understanding

1. A file of 10,241 bytes is stored in 1 KB blocks. How many blocks does it use, and how many bytes are wasted?
2. Why does a Unix inode not store the file's name?
3. What do the entries `.` and `..` in a directory point to?

<details>
<summary>Answers</summary>

1. 10,241 / 1,024 = 10.0009, which rounds up to **11 blocks**. They hold 11 x 1,024 = 11,264 bytes, so **1,023 bytes** are wasted.
2. Names belong to directories. Keeping them out of the inode means renaming a file only changes a directory entry, and the same file can be listed under more than one name.
3. `.` points to the directory's own inode and `..` to its parent's. The root's `..` points to the root itself.

</details>

---

Next: [2. Disk layout and the superblock](02-disk-layout-and-superblock.md)
