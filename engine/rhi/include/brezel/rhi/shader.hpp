#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"

#include <volk.h>

#include <filesystem>
#include <string>
#include <vector>

namespace brezel::rhi {

class Context;

enum class ShaderStage : u8 { vertex, fragment, compute };

struct ShaderSource {
    std::filesystem::path path;
    std::string entry = "main";
    ShaderStage stage = ShaderStage::vertex;
};

// Compiles HLSL to SPIR-V by running DXC (path from the BREZEL_DXC environment variable, else the one CMake
// found or downloaded). Returns the compiler's diagnostics as the error message when the shader does not compile.
Result<std::vector<u32>> compile_hlsl(const ShaderSource& source);

// A VkShaderModule. Move-only; must be destroyed before the Context it came from.
class ShaderModule {
public:
    static Result<ShaderModule> create(const Context& context, const std::vector<u32>& spirv);

    ShaderModule() = default;
    ShaderModule(ShaderModule&& other) noexcept { swap(other); }
    ShaderModule& operator=(ShaderModule&& other) noexcept {
        ShaderModule tmp(std::move(other));
        swap(tmp);
        return *this;
    }
    ShaderModule(const ShaderModule&) = delete;
    ShaderModule& operator=(const ShaderModule&) = delete;
    ~ShaderModule();

    VkShaderModule handle() const { return module_; }
    explicit operator bool() const { return module_ != VK_NULL_HANDLE; }

private:
    void swap(ShaderModule& other) noexcept;

    const Context* context_ = nullptr;
    VkShaderModule module_ = VK_NULL_HANDLE;
};

// A shader compiled from a source file that recompiles when the file changes on disk. A failed recompile keeps the
// last good module and reports the error, so a typo while editing never takes the running app down.
// Limitation: only the file's own modification time is watched, not files it #includes.
class HotShader {
public:
    static Result<HotShader> create(const Context& context, ShaderSource source);

    // Checks the file and recompiles if it changed. Returns true when the module was replaced (callers must rebuild
    // pipelines that used it); the device is idle at that point, so the old module is safe to destroy.
    bool reload_if_changed();

    VkShaderModule handle() const { return module_.handle(); }
    // Increments on each successful reload.
    u32 version() const { return version_; }

private:
    HotShader(const Context& context, ShaderSource source) : context_(&context), source_(std::move(source)) {}

    const Context* context_;
    ShaderSource source_;
    ShaderModule module_;
    std::filesystem::file_time_type stamp_{};
    u32 version_ = 0;
};

} // namespace brezel::rhi
