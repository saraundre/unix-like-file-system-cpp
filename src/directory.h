// directory.h
// Directory entries, path handling and path resolution.

#pragma once

#include <string>
#include <vector>
#include "structures.h"

// ---------------------------------------------------------------------------
// Directory entries
// ---------------------------------------------------------------------------

// Disk address of entry i of a directory.
int getDirAddr(const inode& dir, int i);

DirItem readEntry(const inode& dir, int i);

// Index of the entry called `name`, or -1 if there is none.
int findEntry(const inode& dir, const std::string& name);

// Number of extra blocks needed to add one entry to this directory.
int entryBlocksNeeded(const inode& dir);

// Appends an entry, allocating a new directory block when the last one is full.
void addEntry(int dirInodeAddr, const std::string& name, int inodeAddr);

// Removes entry i by moving the last entry into its place.
void removeEntry(int dirInodeAddr, int i);

// Number of blocks holding a directory's entries.
int dirBlocks(const inode& dir);

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------

// Makes a path absolute and ends it with '/': "file1" in /dir1/ -> "/dir1/file1/".
std::string formatPath(const std::string& path);

// Splits "/a/b/c/" into {"a", "b", "c"}.
std::vector<std::string> splitPath(const std::string& path);

// Resolves a path to an inode address, or -1 if any component is missing.
// Handles absolute and relative paths, "." and "..".
int getPathInodeAddr(const std::string& path);

// Resolves everything but the last component. On success sets the parent
// directory's inode address and the final name, and returns true.
bool resolveParent(const std::string& path, int& parentAddr, std::string& name);

// Full path of the working directory, e.g. "/dir1/".
std::string pwd();

// True if `dirAddr` is the working directory or one of its ancestors.
bool ispwd(int dirAddr);

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------

// Directories: letters and digits. Files: letters and digits plus at most
// one '.', which may not be the first or last character.
bool isvalid(const std::string& name, bool type);
