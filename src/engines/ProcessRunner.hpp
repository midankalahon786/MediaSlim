#pragma once
#include "core/TaskTypes.hpp"
#include <string>
#include <vector>

class ProcessRunner
{
public:
    static ProcessResult run(const std::string &executable,
                             const std::vector<std::string> &args);
};