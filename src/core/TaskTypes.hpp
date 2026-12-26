#pragma once
#include <string>

enum class Preset
{
    Small,
    Balanced,
    HighQuality
};

struct ProcessResult
{
    bool success = false;
    int exitCode = -1;
    std::string output;
    std::string outputPath;
};