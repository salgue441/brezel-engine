#include "brezel/ui/ui.hpp"

#include "brezel/core/log.hpp"
#include "brezel/platform/window.hpp"
#include "brezel/rhi/context.hpp"
#include "brezel/ui/icons.hpp"

#include <SDL3/SDL.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder: the first-run layout

#include <algorithm>
#include <format>
#include <string>

namespace brezel::ui {

namespace {

bool is_srgb(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
}

void forward_event(const void* sdl_event, void*) {
    ImGui_ImplSDL3_ProcessEvent(static_cast<const SDL_Event*>(sdl_event));
}

PFN_vkVoidFunction load_vulkan_function(const char* name, void* instance) {
    return vkGetInstanceProcAddr(static_cast<VkInstance>(instance), name);
}

// Inter for text, Phosphor merged in for icons. Falls back to ImGui's built-in font when the files are missing.
void load_fonts(const std::filesystem::path& dir) {
    ImGuiIO& io = ImGui::GetIO();
    const auto text_font = dir / "Inter.ttf";
    const auto icon_font = dir / "Phosphor.ttf";
    if (!std::filesystem::exists(text_font)) {
        BREZEL_WARN("ui", "font {} not found, using the built-in font", text_font.string());
        io.Fonts->AddFontDefault();
        return;
    }
    // Inter has glyphs of its own in the private-use area, where Phosphor keeps its icons. The first font that has a
    // glyph wins, so keep that range out of Inter or some icons come out as stray letters and arrows.
    static const ImWchar private_use[] = {0xE000, 0xF8FF, 0};
    ImFontConfig text;
    text.GlyphExcludeRanges = private_use;
    io.Fonts->AddFontFromFileTTF(text_font.string().c_str(), 0.0f, &text);
    if (std::filesystem::exists(icon_font)) {
        ImFontConfig merge;
        merge.MergeMode = true;
        merge.PixelSnapH = true;
        io.Fonts->AddFontFromFileTTF(icon_font.string().c_str(), 0.0f, &merge);
    }
}

} // namespace

Result<std::unique_ptr<Ui>> Ui::create(Window& window, const rhi::Context& context, const rhi::Swapchain& swapchain,
                                       const UiDesc& desc) {
    std::unique_ptr<Ui> ui(new Ui());
    ui->window_ = &window;
    ui->color_format_ = swapchain.format();
    ui->layout_file_ = desc.layout_file.string();
    ui->default_layout_ = desc.default_layout;
    ui->apply_default_layout_ = !std::filesystem::exists(desc.layout_file);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = ui->layout_file_.c_str();

    load_fonts(desc.font_dir);
    apply_theme(desc.theme, is_srgb(ui->color_format_), window.content_scale());

    if (!ImGui_ImplSDL3_InitForVulkan(window.native())) {
        ImGui::DestroyContext();
        return fail("ImGui SDL3 backend failed to initialise");
    }
    window.set_raw_event_hook(forward_event, nullptr);

    if (!ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_3, load_vulkan_function, context.instance())) {
        window.set_raw_event_hook(nullptr, nullptr);
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return fail("ImGui could not load Vulkan functions");
    }

    ImGui_ImplVulkan_InitInfo info{}; // zeroed: the backend reads DescriptorPool and others that are left unset
    info.ApiVersion = VK_API_VERSION_1_3;
    info.Instance = context.instance();
    info.PhysicalDevice = context.physical_device();
    info.Device = context.device();
    info.QueueFamily = context.graphics_family();
    info.Queue = context.graphics_queue();
    info.DescriptorPoolSize = 64; // the backend makes its own pool for font and user textures
    info.MinImageCount = 2;
    info.ImageCount = std::max(2u, swapchain.image_count());
    info.UseDynamicRendering = true;
    info.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR};
    info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &ui->color_format_;
    if (!ImGui_ImplVulkan_Init(&info)) {
        window.set_raw_event_hook(nullptr, nullptr);
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return fail("ImGui Vulkan backend failed to initialise");
    }

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = VK_FILTER_LINEAR;
    sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ui->device_ = context.device();
    if (vkCreateSampler(ui->device_, &sampler, nullptr, &ui->sampler_) != VK_SUCCESS) {
        ui->backends_ready_ = true; // the destructor tears the backends down
        return fail("could not create the UI texture sampler");
    }

    ui->backends_ready_ = true;
    BREZEL_INFO("ui", "ImGui {} (docking) ready", IMGUI_VERSION);
    return ui;
}

Ui::~Ui() {
    if (!backends_ready_) return;
    window_->set_raw_event_hook(nullptr, nullptr);
    vkDeviceWaitIdle(device_); // textures and the sampler may still be in use by the last frame
    ImGui_ImplVulkan_Shutdown();
    if (sampler_ != VK_NULL_HANDLE) vkDestroySampler(device_, sampler_, nullptr);
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

Ui::TextureId Ui::add_texture(VkImageView view) {
    const VkDescriptorSet set = ImGui_ImplVulkan_AddTexture(sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return static_cast<TextureId>(reinterpret_cast<std::uintptr_t>(set));
}

void Ui::remove_texture(TextureId id) {
    if (id != 0) ImGui_ImplVulkan_RemoveTexture(reinterpret_cast<VkDescriptorSet>(static_cast<std::uintptr_t>(id)));
}

void Ui::begin_frame() {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);

    if (apply_default_layout_) {
        apply_default_layout_ = false;
        const DefaultLayout& layout = default_layout_;
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);

        ImGuiID centre = dockspace;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, layout.side_fraction, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, layout.side_fraction, nullptr, &centre);
        const ImGuiID bottom = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, layout.bottom_fraction, nullptr, &centre);
        for (const auto& id : layout.left) ImGui::DockBuilderDockWindow(id.c_str(), left);
        for (const auto& id : layout.right) ImGui::DockBuilderDockWindow(id.c_str(), right);
        for (const auto& id : layout.bottom) ImGui::DockBuilderDockWindow(id.c_str(), bottom);
        for (const auto& id : layout.centre) ImGui::DockBuilderDockWindow(id.c_str(), centre);
        ImGui::DockBuilderFinish(dockspace);

        // Windows share a node as tabs; make the first one listed the tab that starts active.
        const std::pair<ImGuiID, const std::vector<std::string>*> regions[] = {
            {left, &layout.left}, {right, &layout.right}, {bottom, &layout.bottom}, {centre, &layout.centre}};
        for (const auto& [node_id, ids] : regions) {
            if (ids->empty()) continue;
            if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(node_id)) node->SelectedTabId = ImHashStr(ids->front().c_str());
        }
    }
}

void Ui::render(const rhi::FrameTarget& target) {
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), target.cmd);
}

bool Ui::wants_mouse() const { return ImGui::GetIO().WantCaptureMouse; }
bool Ui::wants_keyboard() const { return ImGui::GetIO().WantCaptureKeyboard; }
bool Ui::wants_text_input() const { return ImGui::GetIO().WantTextInput; }

void show_performance_panel(const FrameHistory& history, std::string_view gpu_name) {
    const std::string title = std::string(icon::gauge) + "  Performance###performance";
    if (ImGui::Begin(title.c_str())) {
        const float average = history.average();
        const ImGuiStyle& style = ImGui::GetStyle();

        ImGui::TextDisabled("Frame time");
        ImGui::PushFont(nullptr, style.FontSizeBase * 1.8f);
        ImGui::Text("%.2f ms", static_cast<double>(average));
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f fps", average > 0.0f ? static_cast<double>(1000.0f / average) : 0.0);

        const float ceiling = std::max(history.worst() * 1.15f, 4.0f);
        ImGui::PlotLines("##frame_times", history.data(), static_cast<int>(history.size()), history.oldest_offset(),
                         nullptr, 0.0f, ceiling, ImVec2(-FLT_MIN, 72.0f * ImGui::GetStyle().FontScaleDpi));

        ImGui::Spacing();
        ImGui::TextDisabled("Worst");
        ImGui::SameLine();
        ImGui::Text("%.2f ms", static_cast<double>(history.worst()));
        ImGui::TextDisabled("GPU");
        ImGui::SameLine();
        ImGui::TextUnformatted(gpu_name.data(), gpu_name.data() + gpu_name.size());
    }
    ImGui::End();
}

} // namespace brezel::ui
