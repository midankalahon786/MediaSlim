#pragma once
#include "core/TaskTypes.hpp"
#include <cstdint>
#include <string>

class ImageEngine
{
public:
    static ProcessResult compress(const std::string &inputPath, Preset preset);
    static ProcessResult reduceToTargetSize(const std::string &inputPath, int64_t targetBytes);
    static bool isImageExtension(const std::string &extLower);

private:
    static std::string makeOutputPath(const std::string &baseName,
                                      const std::string &ext,
                                      const std::string &suffix);
};