// operations.h
// The file system operations behind each shell command. Each one validates
// its input first, so a failed command leaves the disk unchanged, and
// returns true on success.

#pragma once

#include <string>

bool addFile(const std::string& path, int size);          // createFile
bool rmFile(const std::string& path);                     // deleteFile
bool addDir(const std::string& path, bool isRoot = false);// createDir
bool rmDir(const std::string& path);                      // deleteDir
bool cd(const std::string& path);                         // changeDir
void ls();                                                // dir
bool cat(const std::string& path);                        // cat
bool cp(const std::string& src, const std::string& dest); // cp
void printDiskSpaceUsage();                               // sum
