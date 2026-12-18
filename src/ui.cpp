// ui.cpp
// Console output helpers.

#include "ui.h"

#include <cstdio>
#include <iostream>

using namespace std;

void printError(const string& message)
{
    cout << "  Error: " << message << "\n\n";
}

void printSuccess(const string& message)
{
    cout << "  " << message << "\n\n";
}

string usageBar(int used, int total, int width)
{
    int filled = total == 0 ? 0 : (int)((long long)used * width / total);
    if (used > 0 && filled == 0)
        filled = 1;                      // show that something is in use
    return "[" + string(filled, '#') + string(width - filled, '.') + "]";
}

string formatTime(time_t t)
{
    char buffer[32];
    tm* local = localtime(&t);
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", local);
    return buffer;
}

string formatSize(long long bytes)
{
    char buffer[32];
    if (bytes < 1024)
        snprintf(buffer, sizeof(buffer), "%lld B", bytes);
    else if (bytes < 1024 * 1024)
        snprintf(buffer, sizeof(buffer), "%.1f KB", bytes / 1024.0);
    else
        snprintf(buffer, sizeof(buffer), "%.1f MB", bytes / (1024.0 * 1024.0));
    return buffer;
}

string pad(const string& text, size_t width)
{
    if (text.size() >= width)
        return text.substr(0, width);
    return text + string(width - text.size(), ' ');
}
