#pragma once

#include "brezel/core/error.hpp"

#include <span>
#include <string>

namespace brezel {

struct ProcessResult {
    int exit_code = 0;
    std::string output; // standard output and standard error, interleaved
};

// Runs a program to completion and captures its output. args[0] is the executable; no shell is involved, so
// arguments need no quoting. Meant for tools (the shader compiler), not for anything on the frame path.
Result<ProcessResult> run_process(std::span<const std::string> args);

// Value of an environment variable, or an empty string when unset.
std::string get_env(const char* name);

} // namespace brezel
