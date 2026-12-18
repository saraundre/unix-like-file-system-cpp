// ui.h
// Console output helpers shared by the shell and the operations.

#pragma once

#include <ctime>
#include <string>

// "  Error: <message>"
void printError(const std::string& message);

// "  <message>"
void printSuccess(const std::string& message);

// A text bar such as [########..........] for a used/total ratio.
std::string usageBar(int used, int total, int width);

// "2026-12-18 19:02:11"
std::string formatTime(time_t t);

// "2,048 B", "2.0 KB", "1.3 MB"
std::string formatSize(long long bytes);

// Pads or trims text to an exact width.
std::string pad(const std::string& text, size_t width);
