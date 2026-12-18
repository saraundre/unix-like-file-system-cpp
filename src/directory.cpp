// directory.cpp
// A directory is an inode whose data blocks hold 32-byte entries:
//
//   | ".." | "." | name | name | ... |   32 entries per 1 KB block
//
// Entry 0 points to the parent, entry 1 to the directory itself.

#include "directory.h"

#include <cctype>
#include <cstring>
#include "disk.h"
#include "inode.h"

using namespace std;

// ---------------------------------------------------------------------------
// Directory entries
// ---------------------------------------------------------------------------

int getDirAddr(const inode& dir, int i)
{
    int block  = i / ENTRIES_PER_BLOCK;   // which block of the directory
    int offset = i % ENTRIES_PER_BLOCK;   // which slot in that block
    return getBlockAddr(dir, block) + offset * DIR_ENTRY_SIZE;
}

DirItem readEntry(const inode& dir, int i)
{
    DirItem item;
    fs.seekg(getDirAddr(dir, i), ios::beg);
    fs.read((char*)&item, sizeof(DirItem));
    return item;
}

static void writeEntry(const inode& dir, int i, const DirItem& item)
{
    fs.seekp(getDirAddr(dir, i), ios::beg);
    fs.write((const char*)&item, sizeof(DirItem));
}

int findEntry(const inode& dir, const string& name)
{
    for (int i = 0; i < dir.cntItem; i++)
        if (name == readEntry(dir, i).itemname)
            return i;
    return -1;
}

int dirBlocks(const inode& dir)
{
    return (dir.cntItem + ENTRIES_PER_BLOCK - 1) / ENTRIES_PER_BLOCK;
}

int entryBlocksNeeded(const inode& dir)
{
    if (dir.cntItem % ENTRIES_PER_BLOCK != 0)
        return 0;                                   // room left in the last block
    int nextBlock = dir.cntItem / ENTRIES_PER_BLOCK;
    return nextBlock == DIRECT_BLOCK_NUM ? 2 : 1;   // the first indirect block costs one more
}

void addEntry(int dirInodeAddr, const string& name, int inodeAddr)
{
    inode dir = readInode(dirInodeAddr);
    int index = dir.cntItem;

    // The last block is full: give the directory a new, empty block.
    if (index % ENTRIES_PER_BLOCK == 0)
        bclear(allocBlock(dir, index / ENTRIES_PER_BLOCK));

    DirItem item{};
    strncpy(item.itemname, name.c_str(), MAX_NAME_SIZE - 1);
    item.inodeAddr = inodeAddr;
    writeEntry(dir, index, item);

    dir.cntItem++;
    writeInode(dirInodeAddr, dir);
}

void removeEntry(int dirInodeAddr, int i)
{
    inode dir = readInode(dirInodeAddr);
    int last = dir.cntItem - 1;

    // Keep entries packed: move the last entry into the freed slot.
    if (i != last)
        writeEntry(dir, i, readEntry(dir, last));
    dir.cntItem--;

    // If that emptied the last block, give the block back.
    if (dir.cntItem % ENTRIES_PER_BLOCK == 0)
    {
        int emptyBlock = dir.cntItem / ENTRIES_PER_BLOCK;
        bfree(getBlockAddr(dir, emptyBlock));
        if (emptyBlock < DIRECT_BLOCK_NUM)
            dir.directBlockAddr[emptyBlock] = -1;
        if (emptyBlock == DIRECT_BLOCK_NUM)   // no blocks left behind the indirect block
        {
            bfree(dir.indirectBlockAddr);
            dir.indirectBlockAddr = -1;
        }
    }
    writeInode(dirInodeAddr, dir);
}

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------

string formatPath(const string& path)
{
    string result = path;
    if (result.empty() || result[0] != '/')
        result = pwd() + result;           // relative: prefix the working directory
    if (result.back() != '/')
        result += '/';
    return result;
}

vector<string> splitPath(const string& path)
{
    vector<string> parts;
    string part;
    for (char c : path)
    {
        if (c == '/')
        {
            if (!part.empty())
                parts.push_back(part);
            part.clear();
        }
        else
            part += c;
    }
    if (!part.empty())
        parts.push_back(part);
    return parts;
}

// Walks `parts` from the root, one directory at a time.
static int walk(const vector<string>& parts, size_t count)
{
    int current = rootInodeAddr();
    for (size_t i = 0; i < count; i++)
    {
        inode dir = readInode(current);
        if (dir.type != TYPE_DIR)
            return -1;                      // a file cannot contain anything
        int index = findEntry(dir, parts[i]);
        if (index == -1)
            return -1;
        current = readEntry(dir, index).inodeAddr;
    }
    return current;
}

int getPathInodeAddr(const string& path)
{
    vector<string> parts = splitPath(formatPath(path));
    return walk(parts, parts.size());
}

bool resolveParent(const string& path, int& parentAddr, string& name)
{
    vector<string> parts = splitPath(formatPath(path));
    if (parts.empty())
        return false;                       // "/" has no parent

    parentAddr = walk(parts, parts.size() - 1);
    name = parts.back();
    return parentAddr != -1 && readInode(parentAddr).type == TYPE_DIR;
}

string pwd()
{
    // Climb from the working directory to the root through each "..",
    // looking up each directory's name in its parent.
    string path = "/";
    int current = currDirInodeAddr;
    while (current != rootInodeAddr())
    {
        inode dir = readInode(current);
        int parent = readEntry(dir, 0).inodeAddr;     // entry 0 is ".."
        inode parentDir = readInode(parent);
        for (int i = 2; i < parentDir.cntItem; i++)
        {
            DirItem item = readEntry(parentDir, i);
            if (item.inodeAddr == current)
            {
                path = "/" + string(item.itemname) + path;
                break;
            }
        }
        current = parent;
    }
    return path;
}

bool ispwd(int dirAddr)
{
    int current = currDirInodeAddr;
    while (true)
    {
        if (current == dirAddr)
            return true;
        if (current == rootInodeAddr())
            return false;
        current = readEntry(readInode(current), 0).inodeAddr;   // up one level
    }
}

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------

bool isvalid(const string& name, bool type)
{
    if (name.empty() || name == "." || name == "..")
        return false;

    if (type == TYPE_DIR)
    {
        for (char c : name)
            if (!isalnum((unsigned char)c))
                return false;
        return true;
    }

    // File: alphanumeric, with at most one '.' that is neither first nor last.
    if (!isalnum((unsigned char)name.front()) || name.back() == '.')
        return false;
    bool seenDot = false;
    for (char c : name)
    {
        if (isalnum((unsigned char)c))
            continue;
        if (c == '.' && !seenDot)
        {
            seenDot = true;
            continue;
        }
        return false;
    }
    return true;
}
