# 4. Directories and Path Resolution

> **In this chapter:** how a directory is stored, why every directory contains `.` and `..`, how a path like `/dir1/file1` is turned into an inode, and the rules for valid names.

## 4.1 A directory is just a file of entries

In Unix there is no separate "folder" structure. A directory is an inode of type `DIR` whose data blocks hold a table of **directory entries**. Each entry pairs a name with the address of an inode:

```cpp
struct DirItem {               // 32 bytes
    char itemname[MAX_NAME_SIZE];   // 28 bytes: the name, ending in '\0'
    int  inodeAddr;                 //  4 bytes: where that item's inode is
};
```

```
  One directory entry (32 bytes)
  +------------------------------------------------------+----------------+
  |  itemname: 28 bytes                                  | inodeAddr: 4 B |
  |  f  i  l  e  1  \0 \0 \0 \0 \0 ...                   |     19,072     |
  +------------------------------------------------------+----------------+
```

Entries are exactly 32 bytes, so a 1 KB block holds **1,024 / 32 = 32 entries**, packed with no gaps:

```
  One directory block (1,024 bytes)
  +--------+--------+--------+--------+--------+-----+--------+
  | entry0 | entry1 | entry2 | entry3 | entry4 | ... | entry31|
  |   ..   |   .    | file1  |  dir1  |  dir2  |     |        |
  +--------+--------+--------+--------+--------+-----+--------+
   byte 0   byte 32  byte 64  byte 96  byte 128
```

**Why 28 bytes for the name?** It makes the whole entry 32 bytes, a power of two, so entries never straddle a block boundary and the position of entry *i* is just *i* x 32. A name can be up to 27 characters, because the 28th byte holds the `'\0'` that ends a C string.

## 4.2 The `.` and `..` entries

Every new directory starts with two entries, so `cntItem` begins at 2:

| Entry | Index | Points to | Purpose |
|---|---|---|---|
| `..` | 0 | the parent directory's inode | moving up the tree |
| `.` | 1 | this directory's own inode | referring to "here" |

The root directory is the one exception: it has no parent, so its `..` points to itself.

```mermaid
flowchart TB
    R["/ (root)<br/>.. -> root<br/>. -> root"]
    D1["dir1<br/>.. -> root<br/>. -> dir1"]
    D2["dir2<br/>.. -> root<br/>. -> dir2"]
    R -- "entry 'dir1'" --> D1
    R -- "entry 'dir2'" --> D2
    D1 -. "'..'" .-> R
    D2 -. "'..'" .-> R
```

Here is how `addDir()` builds a new directory's first block:

```cpp
tmpItem.inodeAddr = lastInodeAddr;           // the parent's inode
strcpy(tmpItem.itemname, "..");              // entry 0: ".."
... write at blockAddr

tmpItem.inodeAddr = inodeAddr;               // this directory's own inode
strcpy(tmpItem.itemname, ".");               // entry 1: "."
... write at blockAddr + 32
```

(Simplified: the code sets the characters one by one.)

## 4.3 Finding entry *i* of a directory

Entry *i* lives in the directory's block *i* / 32, at offset (*i* mod 32) x 32:

```cpp
int getDirAddr(inode currInode, int num)
{
    if (num < 320) {                        // 10 direct blocks x 32 entries
        int blocknum = num / 32;            // which block
        int offset   = num % 32;            // which slot in that block
        return currInode.directBlockAddr[blocknum] + offset * 32;
    }
    ... // beyond 320 entries: go through the indirect block
}
```

**Worked example: entry 70.** Block 70 / 32 = **2**, slot 70 mod 32 = **6**, so the entry is at `directBlockAddr[2] + 192`.

```
  Directory with 70+ entries
  direct[0] -> [ entries  0 to 31 ]
  direct[1] -> [ entries 32 to 63 ]
  direct[2] -> [ entries 64 to 95 ]   <- entry 70 is slot 6 here, byte 192
```

### Adding an entry

A new entry always goes at the end, at index `cntItem`. When that index is a multiple of 32, the current block is full, so `addDir()` allocates a fresh block first:

```mermaid
flowchart TD
    S["New entry for a directory"] --> I["cntItem++<br/>index = cntItem - 1"]
    I --> F{"index is a multiple of 32?<br/>(current block full)"}
    F -- no --> W["Write at directBlockAddr[index/32] + (index mod 32) x 32"]
    F -- yes --> B["balloc() a new block<br/>store it in directBlockAddr[index/32]"]
    B --> W
    W --> U["Write the parent inode back to disk"]
```

### How many entries can a directory hold?

The constant `MAX_DIR_NUM` is 8,512. That is the full block capacity of one inode (266 blocks, chapter 3) multiplied by 32 entries per block: 266 x 32 = 8,512. Through its 10 direct blocks alone a directory holds 320 entries.

## 4.4 Paths

A **path** names an item by the directories leading to it.

| Kind | Example | Starts from |
|---|---|---|
| Absolute | `/dir1/file1` | the root, `/` |
| Relative | `file1` (while in `/dir1/`) | the current working directory |

`formatPath()` turns every path into one standard form: absolute, and ending in `/`. A relative path gets the current directory, from `pwd()`, stuck on the front:

```cpp
string formatPath(string path)
{
    if (path[0] != '/')          // relative
        path = pwd() + path;     //   "file1" in /dir1/  ->  "/dir1/file1"
    if (path.back() != '/')
        path.append("/");        //   "/dir1/file1"      ->  "/dir1/file1/"
    return path;
}
```

(Simplified from the original, which handles the two cases in separate branches.)

| Input | Current directory | After `formatPath` |
|---|---|---|
| `/dir1/file1` | anywhere | `/dir1/file1/` |
| `file1` | `/dir1/` | `/dir1/file1/` |
| `dir2` | `/` | `/dir2/` |

## 4.5 Path resolution: walking the tree

**Path resolution** turns a path into an inode address. Unix calls this step `namei` ("name to inode"). The idea is to read one component at a time, look it up in the current directory, and step into what it names.

Resolving `/dir1/file1/`:

```mermaid
sequenceDiagram
    participant P as getPathInodeAddr
    participant R as Root directory
    participant D as dir1
    P->>R: read root inode, scan its entries for "dir1"
    R-->>P: found "dir1" -> inode address of dir1
    P->>D: read dir1's inode, scan its entries for "file1"
    D-->>P: found "file1" -> inode address of file1
    P-->>P: path exhausted, return file1's inode address
```

Step by step, in terms of the disk:

```
  path = "/dir1/file1/"

  1. Take the first component:          "dir1"
  2. Read the root inode, then each of its entries:
        entry 0  ".."      no match
        entry 1  "."       no match
        entry 2  "file1"   no match
        entry 3  "dir1"    match, a DIR  ->  continue inside dir1
  3. Remaining path:                    "/file1/"
  4. Read dir1's inode, then each of its entries:
        entry 0  ".."      no match
        entry 1  "."       no match
        entry 2  "file1"   match, a FILE ->  path finished, return its inode address
```

`getPathInodeAddr()` implements this **recursively**: it handles the first component, then calls itself on the rest of the path, starting from the inode it just found. A helper, `check()`, reports whether only one component is left, which is when the search should stop.

```cpp
for (int i = 0; i < currInode.cntItem; i++) {
    DirItem tmpItem;
    fs.seekg(getDirAddr(currInode, i), ios::beg);
    fs.read((char*)&tmpItem, sizeof(DirItem));        // read entry i
    if (string(tmpItem.itemname) == nextpath) {        // name matches
        if (it is a file and this is the last component)
            return tmpItem.inodeAddr;                  // found it
        if (it is a directory)
            return getPathInodeAddr(rest of path, tmpItem.inodeAddr, ...);  // go deeper
    }
}
return -1;                                             // not found: "path error"
```

(Condensed. The full function has separate branches for each command, which share this same loop.)

### Cost

Each directory level costs a scan of that directory's entries: one inode read plus one read per entry. A path *d* levels deep through directories of *e* entries costs roughly *d* x *e* reads. Real file systems speed this up with a **directory cache** in memory, and very large directories in ext4 use hashed trees instead of a linear list.

## 4.6 Naming rules

`isvalid()` checks a name before anything is created:

| Item | Rule | Valid | Invalid |
|---|---|---|---|
| Directory | letters and digits only | `dir1`, `Photos` | `my dir`, `a.b` |
| File | starts with a letter or digit; letters and digits, plus at most one `.` that is not the last character | `file1`, `notes.txt` | `.hidden`, `a.b.c`, `file.` |

Other checks happen in `addFile()` and `addDir()`:

| Problem | Message |
|---|---|
| Name of 28 characters or more | `name is too long` |
| Name already used in that directory | `has the same name` |

## 4.7 The working directory

The program keeps the inode address of the **current working directory** in a global variable, `currDirInodeAddr`. It starts at the root.

- `cd(path)` resolves the path and sets `currDirInodeAddr` to the result, or prints `path error` if it cannot be found.
- `pwd()` rebuilds the full path text, for example `/dir1/`, which the shell shows as its prompt.
- `deleteDir` refuses to delete the directory you are standing in, with the message `can't delete the current working path`.

## Check your understanding

1. A directory has `cntItem = 33`. How many blocks do its entries use?
2. What is the byte offset, inside its block, of entry 40?
3. While in `/dir2/`, which inode does the path `..` lead to?

<details>
<summary>Answers</summary>

1. Entries 0 to 31 fill the first block, entry 32 starts a second: **2 blocks**.
2. 40 mod 32 = 8, and 8 x 32 = **256 bytes** into the directory's second block.
3. `..` in dir2 points to dir2's parent, **the root**.

</details>

---

Previous: [3. Inodes and block addressing](03-inodes-and-block-addressing.md) · Next: [5. Free space allocation](05-free-space-allocation.md)
