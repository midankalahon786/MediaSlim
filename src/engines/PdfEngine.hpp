#pragma once
#include "core/TaskTypes.hpp"
#include <cstdint>
#include <string>
#include <vector>

class PdfEngine
{
public:
    static ProcessResult compress(const std::string &inputPath, Preset preset);
    static ProcessResult merge(const std::vector<std::string> &inputPaths);
    static ProcessResult reduceToTargetSize(const std::string &inputPath, int64_t targetBytes);

private:
    static std::string makeOutputPath(const std::string &baseName,
                                      const std::string &suffix);
    static std::string presetToGsSetting(Preset preset);
};