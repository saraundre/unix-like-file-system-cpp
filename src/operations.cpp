// operations.cpp
// File and directory operations. Every function checks all of its
// preconditions before allocating anything, so a failed command never
// leaves the disk half-changed.

#include "operations.h"

#include <cstdio>
#include <iostream>
#include "directory.h"
#include "disk.h"
#include "inode.h"
#include "ui.h"

using namespace std;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Number of data blocks needed for `size` bytes (division rounding up).
static int blocksFor(int size)
{
    return (size + BLOCK_SIZE - 1) / BLOCK_SIZE;
}

// Checks shared by file and directory creation. On success sets the parent
// directory and the new item's name.
static bool checkNewItem(const string& path, bool type, int& parentAddr, string& name)
{
    if (!resolveParent(path, parentAddr, name))
    {
        printError("path not found");
        return false;
    }
    if ((int)name.size() >= MAX_NAME_SIZE)
    {
        printError("name is too long (maximum " + to_string(MAX_NAME_SIZE - 1) + " characters)");
        return false;
    }
    if (!isvalid(name, type))
    {
        printError(type == TYPE_DIR
            ? "invalid name: use letters and digits only"
            : "invalid name: use letters and digits, with an optional extension such as notes.txt");
        return false;
    }
    inode parent = readInode(parentAddr);
    if (findEntry(parent, name) != -1)
    {
        printError("'" + name + "' already exists");
        return false;
    }
    if (parent.cntItem >= MAX_DIR_NUM)
    {
        printError("directory is full");
        return false;
    }
    return true;
}

// Creates a file inode with `size` bytes of storage. If `fill` is true the
// blocks receive generated content. Returns the inode address, or -1.
static int createFile(const string& path, int size, bool fill)
{
    int parentAddr;
    string name;
    if (!checkNewItem(path, TYPE_FILE, parentAddr, name))
        return -1;

    if (size < 0 || size > MAX_FILE_SIZE)
    {
        printError("file is too large (maximum " + to_string(MAX_FILE_SIZE / BLOCK_SIZE) + " KB)");
        return -1;
    }

    int blocks = blocksFor(size);
    int needed = blocksNeeded(blocks) + entryBlocksNeeded(readInode(parentAddr));
    if (sb.freeBlockNum < needed || sb.freeInodeNum == 0)
    {
        printError("not enough free space");
        return -1;
    }

    // Allocate the inode and its data blocks.
    int inodeAddr = ialloc();
    inode node = newInode(TYPE_FILE, inodeAddr);
    node.fileSize = size;
    node.cntItem  = blocks;
    for (int i = 0; i < blocks; i++)
    {
        int blockAddr = allocBlock(node, i);
        if (fill)
            bwrite(blockAddr);
    }
    writeInode(inodeAddr, node);

    // Link it into its parent directory, then persist the metadata.
    addEntry(parentAddr, name, inodeAddr);
    saveMetadata();
    return inodeAddr;
}

// Total size of the files inside a directory, including subdirectories.
static long long contentSize(int dirAddr)
{
    inode dir = readInode(dirAddr);
    long long total = 0;
    for (int i = 2; i < dir.cntItem; i++)
    {
        int childAddr = readEntry(dir, i).inodeAddr;
        inode child = readInode(childAddr);
        total += child.type == TYPE_DIR ? contentSize(childAddr) : child.fileSize;
    }
    return total;
}

// "1 block", "2 blocks"
static string plural(int n, const string& word)
{
    return to_string(n) + " " + word + (n == 1 ? "" : "s");
}

// Groups digits: 16384 -> "16,384".
static string withCommas(long long n)
{
    string digits = to_string(n);
    for (int i = (int)digits.size() - 3; i > 0; i -= 3)
        digits.insert(i, ",");
    return digits;
}

// ---------------------------------------------------------------------------
// createFile
// ---------------------------------------------------------------------------

bool addFile(const string& path, int size)
{
    if (createFile(path, size, true) == -1)
        return false;

    int blocks = blocksFor(size);
    printSuccess("Created file '" + splitPath(formatPath(path)).back() + "' ("
                 + formatSize(size) + ", " + plural(blocksNeeded(blocks), "block") + ")");
    return true;
}

// ---------------------------------------------------------------------------
// deleteFile
// ---------------------------------------------------------------------------

bool rmFile(const string& path)
{
    int parentAddr;
    string name;
    if (!resolveParent(path, parentAddr, name) || name == "." || name == "..")
    {
        printError("path not found");
        return false;
    }
    inode parent = readInode(parentAddr);
    int index = findEntry(parent, name);
    if (index == -1)
    {
        printError("path not found");
        return false;
    }
    int inodeAddr = readEntry(parent, index).inodeAddr;
    inode node = readInode(inodeAddr);
    if (node.type == TYPE_DIR)
    {
        printError("'" + name + "' is a directory; use deleteDir");
        return false;
    }

    // Return the blocks and the inode, then unlink the name.
    int freed = blocksNeeded(node.cntItem);
    freeBlocks(node, node.cntItem);
    ifree(inodeAddr);
    removeEntry(parentAddr, index);
    saveMetadata();

    printSuccess("Deleted file '" + name + "' and freed " + plural(freed, "block"));
    return true;
}

// ---------------------------------------------------------------------------
// createDir
// ---------------------------------------------------------------------------

bool addDir(const string& path, bool isRoot)
{
    if (isRoot)
    {
        // The root is inode 0, and its ".." points to itself.
        int rootAddr = ialloc();
        writeInode(rootAddr, newInode(TYPE_DIR, rootAddr));
        addEntry(rootAddr, "..", rootAddr);
        addEntry(rootAddr, ".", rootAddr);
        saveMetadata();
        return true;
    }

    int parentAddr;
    string name;
    if (!checkNewItem(path, TYPE_DIR, parentAddr, name))
        return false;

    int needed = 1 + entryBlocksNeeded(readInode(parentAddr));
    if (sb.freeBlockNum < needed || sb.freeInodeNum == 0)
    {
        printError("not enough free space");
        return false;
    }

    // New directory with its two standard entries.
    int inodeAddr = ialloc();
    writeInode(inodeAddr, newInode(TYPE_DIR, inodeAddr));
    addEntry(inodeAddr, "..", parentAddr);   // entry 0: parent
    addEntry(inodeAddr, ".", inodeAddr);     // entry 1: itself

    addEntry(parentAddr, name, inodeAddr);
    saveMetadata();

    printSuccess("Created directory '" + name + "'");
    return true;
}

// ---------------------------------------------------------------------------
// deleteDir
// ---------------------------------------------------------------------------

bool rmDir(const string& path)
{
    int inodeAddr = getPathInodeAddr(path);
    if (inodeAddr == -1)
    {
        printError("path not found");
        return false;
    }
    if (inodeAddr == rootInodeAddr())
    {
        printError("cannot delete the root directory");
        return false;
    }
    inode node = readInode(inodeAddr);
    if (node.type != TYPE_DIR)
    {
        printError("not a directory; use deleteFile");
        return false;
    }
    if (ispwd(inodeAddr))
    {
        printError("cannot delete the current directory or one of its parents");
        return false;
    }
    if (node.cntItem > 2)
    {
        printError("directory is not empty");
        return false;
    }

    // Find the parent through the directory's own ".." entry, and the entry
    // that names it by inode address. Going by the typed name would fail for
    // paths such as "dir1/." whose last component is not the directory's name.
    int parentAddr = readEntry(node, 0).inodeAddr;
    inode parent = readInode(parentAddr);
    int index = -1;
    for (int i = 2; i < parent.cntItem && index == -1; i++)
        if (readEntry(parent, i).inodeAddr == inodeAddr)
            index = i;
    string name = readEntry(parent, index).itemname;

    freeBlocks(node, dirBlocks(node));
    ifree(inodeAddr);
    removeEntry(parentAddr, index);
    saveMetadata();

    printSuccess("Deleted directory '" + name + "'");
    return true;
}

// ---------------------------------------------------------------------------
// changeDir
// ---------------------------------------------------------------------------

bool cd(const string& path)
{
    int inodeAddr = getPathInodeAddr(path);
    if (inodeAddr == -1)
    {
        printError("path not found");
        return false;
    }
    if (readInode(inodeAddr).type != TYPE_DIR)
    {
        printError("not a directory");
        return false;
    }
    currDirInodeAddr = inodeAddr;
    printSuccess("Now in " + pwd());
    return true;
}

// ---------------------------------------------------------------------------
// dir
// ---------------------------------------------------------------------------

void ls()
{
    inode dir = readInode(currDirInodeAddr);

    cout << "  " << pad("Name", 28) << pad("Type", 7) << pad("Size", 11) << "Created\n";
    cout << "  " << string(27, '-') << " " << string(6, '-') << " "
         << string(10, '-') << " " << string(19, '-') << "\n";

    int files = 0, dirs = 0;
    for (int i = 2; i < dir.cntItem; i++)   // skip ".." and "."
    {
        DirItem item = readEntry(dir, i);
        inode child = readInode(item.inodeAddr);
        bool isDir = child.type == TYPE_DIR;
        long long size = isDir ? contentSize(item.inodeAddr) : child.fileSize;

        cout << "  " << pad(item.itemname, 28)
             << pad(isDir ? "DIR" : "FILE", 7)
             << pad(formatSize(size), 11)
             << formatTime(child.createTime) << "\n";
        (isDir ? dirs : files)++;
    }

    if (files + dirs == 0)
        cout << "  (empty)\n";
    cout << "\n  " << files << (files == 1 ? " file, " : " files, ")
         << dirs << (dirs == 1 ? " directory" : " directories") << "\n\n";
}

// ---------------------------------------------------------------------------
// cat
// ---------------------------------------------------------------------------

bool cat(const string& path)
{
    int inodeAddr = getPathInodeAddr(path);
    if (inodeAddr == -1)
    {
        printError("path not found");
        return false;
    }
    inode node = readInode(inodeAddr);
    if (node.type == TYPE_DIR)
    {
        printError("not a file");
        return false;
    }
    if (node.fileSize == 0)
    {
        printSuccess("(empty file)");
        return true;
    }

    // Read the stored bytes block by block and print 64 characters per line.
    const int LINE = 64;
    int remaining = node.fileSize;
    int column = 0;
    char block[BLOCK_SIZE];
    for (int b = 0; remaining > 0; b++)
    {
        fs.seekg(getBlockAddr(node, b), ios::beg);
        fs.read(block, BLOCK_SIZE);
        int count = remaining < BLOCK_SIZE ? remaining : BLOCK_SIZE;
        for (int i = 0; i < count; i++)
        {
            if (column == 0)
                cout << "  ";
            cout << block[i];
            if (++column == LINE)
            {
                cout << "\n";
                column = 0;
            }
        }
        remaining -= count;
    }
    if (column != 0)
        cout << "\n";
    cout << "\n  " << formatSize(node.fileSize) << " in " << plural(node.cntItem, "block") << "\n\n";
    return true;
}

// ---------------------------------------------------------------------------
// cp
// ---------------------------------------------------------------------------

bool cp(const string& src, const string& dest)
{
    int srcAddr = getPathInodeAddr(src);
    if (srcAddr == -1)
    {
        printError("source not found");
        return false;
    }
    inode srcNode = readInode(srcAddr);
    if (srcNode.type == TYPE_DIR)
    {
        printError("source is a directory");
        return false;
    }

    // An existing destination file is replaced.
    int existing = getPathInodeAddr(dest);
    if (existing == srcAddr)
    {
        printError("source and destination are the same file");
        return false;
    }
    if (existing != -1)
    {
        if (readInode(existing).type == TYPE_DIR)
        {
            printError("destination is a directory");
            return false;
        }
        if (!rmFile(dest))
            return false;
    }

    int destAddr = createFile(dest, srcNode.fileSize, false);
    if (destAddr == -1)
        return false;

    // Copy the data one block at a time.
    inode destNode = readInode(destAddr);
    char block[BLOCK_SIZE];
    for (int i = 0; i < srcNode.cntItem; i++)
    {
        fs.seekg(getBlockAddr(srcNode, i), ios::beg);
        fs.read(block, BLOCK_SIZE);
        fs.seekp(getBlockAddr(destNode, i), ios::beg);
        fs.write(block, BLOCK_SIZE);
    }
    fs.flush();

    printSuccess("Copied to '" + splitPath(formatPath(dest)).back() + "' ("
                 + formatSize(srcNode.fileSize) + ")");
    return true;
}

// ---------------------------------------------------------------------------
// sum
// ---------------------------------------------------------------------------

void printDiskSpaceUsage()
{
    int usedBlocks = sb.totalBlockNum - sb.freeBlockNum;
    int usedInodes = sb.totalInodeNum - sb.freeInodeNum;

    auto row = [](const string& label, int used, int free, int total) {
        char percent[16];
        snprintf(percent, sizeof(percent), "%5.1f%%", 100.0 * used / total);
        cout << "  " << pad(label, 8) << usageBar(used, total, 30) << " " << percent
             << "   " << withCommas(used) << " used, "
             << withCommas(free) << " free of " << withCommas(total) << "\n";
    };

    cout << "  Disk usage\n";
    cout << "  " << string(78, '-') << "\n";
    row("Blocks", usedBlocks, sb.freeBlockNum, sb.totalBlockNum);
    row("Inodes", usedInodes, sb.freeInodeNum, sb.totalInodeNum);
    cout << "  " << string(78, '-') << "\n";
    cout << "  " << withCommas(METADATA_BLOCKS) << " blocks hold metadata (superblock, bitmaps, inode table).\n\n";
}
