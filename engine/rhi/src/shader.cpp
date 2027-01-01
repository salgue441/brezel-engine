#include "brezel/rhi/shader.hpp"

#include "brezel/core/log.hpp"
#include "brezel/platform/process.hpp"
#include "brezel/rhi/context.hpp"

#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>

#ifndef BREZEL_DXC_PATH
#define BREZEL_DXC_PATH ""
#endif

namespace brezel::rhi {

namespace {

const char* profile_prefix(ShaderStage stage) {
    switch (stage) {
    case ShaderStage::vertex: return "vs";
    case ShaderStage::fragment: return "ps";
    case ShaderStage::compute: return "cs";
    }
    return "vs";
}

std::string dxc_path() {
    if (auto env = get_env("BREZEL_DXC"); !env.empty()) return env;
    return BREZEL_DXC_PATH;
}

} // namespace

Result<std::vector<u32>> compile_hlsl(const ShaderSource& source) {
    const std::string dxc = dxc_path();
    if (dxc.empty()) return fail("no DXC available: configure with BREZEL_FETCH_DXC=ON or set BREZEL_DXC");
    if (!std::filesystem::exists(source.path)) return fail(std::format("shader not found: {}", source.path.string()));

    // Unique per process so two running apps do not overwrite each other's output.
    const auto out = std::filesystem::temp_directory_path() /
                     std::format("brezel-{}-{}.spv", source.path.stem().string(), static_cast<u64>(std::hash<std::string>{}(
                                                                                      source.path.string() + source.entry)));
    const std::vector<std::string> args = {
        dxc,
        "-spirv",
        "-T",
        std::format("{}_6_6", profile_prefix(source.stage)),
        "-E",
        source.entry,
        "-fspv-target-env=vulkan1.3",
        "-Fo",
        out.string(),
        source.path.string(),
    };

    auto run = run_process(args);
    if (!run) return std::unexpected(run.error());
    if (run->exit_code != 0)
        return fail(std::format("{} ({}) failed to compile:\n{}", source.path.filename().string(), source.entry, run->output));

    std::ifstream file(out, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    std::error_code ignored;
    std::filesystem::remove(out, ignored);

    if (bytes.size() < 20 || bytes.size() % 4 != 0) return fail("DXC produced no valid SPIR-V");
    std::vector<u32> spirv(bytes.size() / 4);
    std::memcpy(spirv.data(), bytes.data(), bytes.size());
    if (spirv[0] != 0x07230203u) return fail("DXC output is not SPIR-V (bad magic number)");
    return spirv;
}

Result<ShaderModule> ShaderModule::create(const Context& context, const std::vector<u32>& spirv) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = spirv.size() * sizeof(u32);
    info.pCode = spirv.data();

    ShaderModule module;
    if (const VkResult r = vkCreateShaderModule(context.device(), &info, nullptr, &module.module_); r != VK_SUCCESS)
        return fail(std::format("vkCreateShaderModule failed ({})", static_cast<int>(r)));
    module.context_ = &context;
    return module;
}

void ShaderModule::swap(ShaderModule& other) noexcept {
    std::swap(context_, other.context_);
    std::swap(module_, other.module_);
}

ShaderModule::~ShaderModule() {
    if (module_) vkDestroyShaderModule(context_->device(), module_, nullptr);
}

Result<HotShader> HotShader::create(const Context& context, ShaderSource source) {
    HotShader shader(context, std::move(source));
    auto spirv = compile_hlsl(shader.source_);
    if (!spirv) return std::unexpected(spirv.error());
    auto module = ShaderModule::create(context, *spirv);
    if (!module) return std::unexpected(module.error());
    shader.module_ = std::move(*module);
    shader.stamp_ = std::filesystem::last_write_time(shader.source_.path);
    shader.version_ = 1;
    return shader;
}

bool HotShader::reload_if_changed() {
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(source_.path, ec);
    if (ec || stamp == stamp_) return false;
    stamp_ = stamp; // remember it even on failure, so a broken file is compiled once, not every frame

    auto spirv = compile_hlsl(source_);
    if (!spirv) {
        BREZEL_ERROR("shader", "{}", spirv.error().message);
        return false;
    }
    auto module = ShaderModule::create(*context_, *spirv);
    if (!module) {
        BREZEL_ERROR("shader", "{}", module.error().message);
        return false;
    }

    vkDeviceWaitIdle(context_->device()); // the old module may still be referenced by in-flight pipelines
    module_ = std::move(*module);
    ++version_;
    BREZEL_INFO("shader", "reloaded {} ({}), version {}", source_.path.filename().string(), source_.entry, version_);
    return true;
}

} // namespace brezel::rhi
