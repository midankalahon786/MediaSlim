#pragma once
#include "core/TaskTypes.hpp"
#include <string>
#include <vector>

class MediaEngine
{
public:
    static ProcessResult compress(const std::string &inputPath, Preset preset);
    static ProcessResult merge(const std::vector<std::string> &inputPaths);

    static bool isVideoExtension(const std::string &extLower);
    static bool isAudioExtension(const std::string &extLower);

private:
    static std::string makeOutputPath(const std::string &baseName,
                                      const std::string &ext,
                                      const std::string &suffix);
};