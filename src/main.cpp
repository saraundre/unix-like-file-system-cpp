// main.cpp
// Interactive shell for the Unix-style file system.
//
// Start-up:  load ufs.sys (creating and formatting it on first run)
// Loop:      print the prompt, read a command, ask for its arguments,
//            run the matching operation

#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

#include "directory.h"
#include "disk.h"
#include "operations.h"
#include "ui.h"

using namespace std;

static void printBanner()
{
    cout << "\n"
         << "  +--------------------------------------------------------+\n"
         << "  |                 UNIX-STYLE FILE SYSTEM                 |\n"
         << "  |  16 MB virtual disk  |  1 KB blocks  |  1,024 inodes   |\n"
         << "  +--------------------------------------------------------+\n"
         << "  Type 'help' for the list of commands, 'exit' to quit.\n\n";
}

static void printHelp()
{
    struct Command { const char* name; const char* description; };
    const Command commands[] = {
        { "createFile", "Create a file of a given size in KB" },
        { "deleteFile", "Delete a file and free its blocks" },
        { "createDir",  "Create a directory" },
        { "deleteDir",  "Delete an empty directory" },
        { "changeDir",  "Change the working directory (.. goes up)" },
        { "dir",        "List the working directory" },
        { "cat",        "Print the contents of a file" },
        { "cp",         "Copy a file" },
        { "sum",        "Show block and inode usage" },
        { "format",     "Erase the disk and start again" },
        { "help",       "Show this list" },
        { "exit",       "Close the file system" },
    };

    cout << "  " << pad("Command", 13) << "Description\n";
    cout << "  " << string(12, '-') << " " << string(44, '-') << "\n";
    for (const Command& c : commands)
        cout << "  " << pad(c.name, 13) << c.description << "\n";
    cout << "\n  Paths may be absolute (/dir1/file1) or relative (file1, ../file2).\n\n";
}

// Prints a prompt and reads one word. Returns false at end of input.
static bool ask(const string& prompt, string& value)
{
    cout << "  " << prompt << ": ";
    return static_cast<bool>(cin >> value);
}

int main()
{
    srand((unsigned)time(nullptr));
    printBanner();
    Load();

    string command;
    while (true)
    {
        cout << "ufs:" << pwd() << "> ";
        if (!(cin >> command))
            break;                               // end of input
        cout << "\n";

        string a, b;
        if (command == "createFile")
        {
            if (!ask("File name", a) || !ask("Size in KB", b))
                break;
            char* end = nullptr;
            long kb = strtol(b.c_str(), &end, 10);
            if (*end != '\0' || kb < 0)
                printError("size must be a whole number of KB");
            else if (kb > MAX_FILE_SIZE / BLOCK_SIZE)
                printError("file is too large (maximum " + to_string(MAX_FILE_SIZE / BLOCK_SIZE) + " KB)");
            else
                addFile(a, (int)kb * BLOCK_SIZE);
        }
        else if (command == "deleteFile")
        {
            if (!ask("File path", a)) break;
            rmFile(a);
        }
        else if (command == "createDir")
        {
            if (!ask("Directory name", a)) break;
            addDir(a);
        }
        else if (command == "deleteDir")
        {
            if (!ask("Directory path", a)) break;
            rmDir(a);
        }
        else if (command == "changeDir")
        {
            if (!ask("Directory path", a)) break;
            cd(a);
        }
        else if (command == "dir")
            ls();
        else if (command == "cat")
        {
            if (!ask("File path", a)) break;
            cat(a);
        }
        else if (command == "cp")
        {
            if (!ask("Source file", a) || !ask("Destination", b)) break;
            cp(a, b);
        }
        else if (command == "sum")
            printDiskSpaceUsage();
        else if (command == "format")
        {
            if (!ask("Erase everything on the disk? (y/n)", a)) break;
            if (a == "y" || a == "Y")
            {
                format();
                printSuccess("Disk formatted. " + to_string(sb.freeBlockNum) + " blocks and "
                             + to_string(sb.freeInodeNum) + " inodes free.");
            }
            else
                printSuccess("Format cancelled.");
        }
        else if (command == "help")
            printHelp();
        else if (command == "exit")
            break;
        else
            printError("unknown command '" + command + "'. Type 'help' for the list.");
    }

    fs.close();
    cout << "\n  Disk image saved. Goodbye.\n";
    return 0;
}
