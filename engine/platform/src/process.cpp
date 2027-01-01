#include "brezel/platform/process.hpp"

#include <SDL3/SDL.h>

#include <format>
#include <vector>

namespace brezel {

std::string get_env(const char* name) {
    const char* value = SDL_getenv(name);
    return value ? value : "";
}

Result<ProcessResult> run_process(std::span<const std::string> args) {
    if (args.empty()) return fail("run_process needs an executable");

    std::vector<const char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);

    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) return fail(std::format("could not start '{}': {}", args[0], SDL_GetError()));

    ProcessResult result;
    size_t size = 0;
    void* data = SDL_ReadProcess(process, &size, &result.exit_code); // blocks until the program exits
    if (data) {
        result.output.assign(static_cast<const char*>(data), size);
        SDL_free(data);
    }
    SDL_DestroyProcess(process);
    return result;
}

} // namespace brezel
