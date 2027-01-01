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
#include <cmath>
#include <cstdio>
#include <format>
#include <string>
#include <utility>
#include <vector>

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

ImFont* g_mono = nullptr; // JetBrains Mono, for the console and other fixed-width text; null when the file is missing

// Inter for text, Phosphor merged in for icons, JetBrains Mono as a separate font. Falls back to ImGui's built-in font
// when the files are missing.
void load_fonts(const std::filesystem::path& dir) {
    ImGuiIO& io = ImGui::GetIO();
    const auto text_font = dir / "Inter.ttf";
    const auto icon_font = dir / "Phosphor.ttf";
    const auto mono_font = dir / "JetBrainsMono-Regular.ttf";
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
    if (std::filesystem::exists(mono_font)) g_mono = io.Fonts->AddFontFromFileTTF(mono_font.string().c_str(), 0.0f);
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
    g_mono = nullptr;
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
void Ui::focus_window(const std::string& id) { ImGui::SetWindowFocus(id.c_str()); }

void push_monospace_font(float scale) {
    ImGui::PushFont(g_mono, ImGui::GetStyle().FontSizeBase * scale); // null keeps the current font
}
void pop_monospace_font() { ImGui::PopFont(); }

namespace {

ImU32 to_u32(const float* c, float alpha = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3] * alpha));
}

// The smallest "round" frame budget above `value`, so the graph's top edge sits on a meaningful number.
float nice_ceiling(float value) {
    for (const float step : {5.0f, 8.33f, 12.5f, 16.67f, 25.0f, 33.33f, 50.0f, 100.0f, 200.0f, 500.0f})
        if (value <= step) return step;
    return value * 1.1f;
}

// A filled strip under one line segment, fading from `top_alpha` at the line to nothing at the baseline.
void fill_under(ImDrawList* dl, ImVec2 a, ImVec2 b, float baseline, ImU32 top, ImU32 bottom) {
    const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(6, 4);
    const auto base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    for (const int i : {0, 1, 2, 0, 2, 3}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i));
    dl->PrimWriteVtx(a, white, top);
    dl->PrimWriteVtx(b, white, top);
    dl->PrimWriteVtx({b.x, baseline}, white, bottom);
    dl->PrimWriteVtx({a.x, baseline}, white, bottom);
}

// One compact statistic: a small dim label over a value.
void stat(const char* label, float milliseconds) {
    ImGui::TextDisabled("%s", label);
    ImGui::Text("%.2f", static_cast<double>(milliseconds));
    ImGui::SameLine(0.0f, 3.0f);
    ImGui::TextDisabled("ms");
}

} // namespace

void show_performance_panel(const FrameHistory& history, std::string_view gpu_name) {
    const std::string title = std::string(icon::gauge) + "  Performance###performance";
    if (ImGui::Begin(title.c_str())) {
        const Palette& pal = palette();
        const ImGuiStyle& style = ImGui::GetStyle();
        const float dpi = style.FontScaleDpi;
        const float average = history.average();
        const float fps = average > 0.0f ? 1000.0f / average : 0.0f;
        const float* status = fps >= 59.0f ? pal.success : fps >= 30.0f ? pal.warning : pal.danger;

        // Headline: the frame time, with a status chip on the right.
        ImGui::TextDisabled("FRAME TIME");
        ImGui::PushFont(nullptr, style.FontSizeBase * 2.0f);
        ImGui::Text("%.1f", static_cast<double>(average));
        ImGui::PopFont();
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("ms");
        {
            char chip[24];
            std::snprintf(chip, sizeof(chip), "%.0f FPS", static_cast<double>(fps));
            const ImVec2 text = ImGui::CalcTextSize(chip);
            const ImVec2 pad(9.0f * dpi, 4.0f * dpi);
            const ImVec2 size(text.x + pad.x * 2.0f, text.y + pad.y * 2.0f);
            const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            ImGui::SameLine();
            const ImVec2 at(right - size.x, ImGui::GetCursorScreenPos().y + 6.0f * dpi);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(at, {at.x + size.x, at.y + size.y}, to_u32(status, 0.16f), size.y * 0.5f);
            dl->AddRect(at, {at.x + size.x, at.y + size.y}, to_u32(status, 0.45f), size.y * 0.5f);
            dl->AddText({at.x + pad.x, at.y + pad.y}, to_u32(status), chip);
        }
        ImGui::Spacing();

        // The graph.
        const ImVec2 size(ImGui::GetContentRegionAvail().x, 124.0f * dpi);
        const ImVec2 card_min = ImGui::GetCursorScreenPos();
        const ImVec2 card_max(card_min.x + size.x, card_min.y + size.y);
        ImGui::InvisibleButton("##frame_graph", size);
        const bool hovered = ImGui::IsItemHovered();

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float radius = style.FrameRounding + 2.0f;
        dl->AddRectFilled(card_min, card_max, to_u32(pal.terminal), radius);
        dl->AddRect(card_min, card_max, to_u32(pal.border), radius);

        const float label_space = 38.0f * dpi;
        const ImVec2 inner_min(card_min.x + 10.0f * dpi, card_min.y + 12.0f * dpi);
        const ImVec2 inner_max(card_max.x - label_space, card_max.y - 12.0f * dpi);
        const float width = inner_max.x - inner_min.x;
        const float height = inner_max.y - inner_min.y;
        // Scale to the 95th percentile, not the worst frame: one hitch should poke out of the top, not flatten the rest.
        float typical = 4.0f;
        if (history.size() > 0) {
            std::vector<float> sorted(history.size());
            for (usize i = 0; i < sorted.size(); ++i) sorted[i] = history.at(i);
            const usize rank = static_cast<usize>(static_cast<float>(sorted.size() - 1) * 0.95f);
            std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(rank), sorted.end());
            typical = std::max(sorted[rank] * 1.5f, 4.0f);
        }
        const float ceiling = nice_ceiling(typical);
        const auto y_of = [&](float ms) { return inner_max.y - std::min(ms / ceiling, 1.0f) * height; };

        ImFont* font = ImGui::GetFont();
        const float small = ImGui::GetFontSize() * 0.8f;
        dl->PushClipRect(card_min, card_max, true);

        // Budget lines: the frame times that mean 60 and 30 frames per second.
        for (const float budget : {16.67f, 33.33f}) {
            if (budget >= ceiling * 0.98f) continue;
            const float y = y_of(budget);
            dl->AddLine({inner_min.x, y}, {inner_max.x, y}, to_u32(pal.grid), 1.0f);
            char label[16];
            std::snprintf(label, sizeof(label), "%.0f fps", static_cast<double>(1000.0f / budget));
            dl->AddText(font, small, {inner_max.x + 6.0f * dpi, y - small * 0.5f}, to_u32(pal.text_dim, 0.7f), label);
        }
        dl->AddLine({inner_min.x, inner_max.y}, {inner_max.x, inner_max.y}, to_u32(pal.grid), 1.0f);
        {
            char label[16];
            std::snprintf(label, sizeof(label), "%.0f ms", static_cast<double>(ceiling));
            dl->AddText(font, small, {inner_max.x + 6.0f * dpi, inner_min.y - small * 0.5f}, to_u32(pal.text_dim, 0.7f), label);
        }

        // The samples, lightly smoothed for the line (the numbers shown stay exact). New frames enter on the right.
        const usize count = history.size();
        if (count >= 2) {
            const float step = width / static_cast<float>(FrameHistory::kCapacity - 1);
            std::vector<ImVec2> points(count);
            for (usize i = 0; i < count; ++i) {
                const float before = history.at(i > 0 ? i - 1 : i);
                const float after = history.at(i + 1 < count ? i + 1 : i);
                const float smooth = (before + 2.0f * history.at(i) + after) * 0.25f;
                points[i] = {inner_max.x - static_cast<float>(count - 1 - i) * step, y_of(smooth)};
            }
            const ImU32 fill_top = to_u32(pal.accent, 0.34f);
            const ImU32 fill_bottom = to_u32(pal.accent, 0.0f);
            for (usize i = 0; i + 1 < count; ++i) fill_under(dl, points[i], points[i + 1], inner_max.y, fill_top, fill_bottom);
            dl->AddPolyline(points.data(), static_cast<int>(count), to_u32(pal.accent, 0.18f), ImDrawFlags_RoundCornersAll, 5.0f * dpi);
            dl->AddPolyline(points.data(), static_cast<int>(count), to_u32(pal.accent), ImDrawFlags_RoundCornersAll, 1.6f * dpi);

            // The newest sample, with a soft halo.
            const ImVec2 head = points.back();
            dl->AddCircleFilled(head, 7.0f * dpi, to_u32(pal.accent, 0.18f));
            dl->AddCircleFilled(head, 3.2f * dpi, to_u32(pal.accent));
            dl->AddCircleFilled(head, 1.4f * dpi, to_u32(pal.text));

            // Hover: a crosshair on the nearest sample and its exact value.
            if (hovered) {
                const float mouse_x = ImGui::GetIO().MousePos.x;
                const auto nearest = static_cast<usize>(std::clamp(
                    std::lround((mouse_x - points.front().x) / std::max(step, 0.001f)), 0L, static_cast<long>(count - 1)));
                const ImVec2 p = points[nearest];
                dl->AddLine({p.x, inner_min.y}, {p.x, inner_max.y}, to_u32(pal.text_dim, 0.45f), 1.0f);
                dl->AddCircleFilled(p, 3.5f * dpi, to_u32(pal.text));

                const float ms = history.at(nearest);
                char text[40];
                std::snprintf(text, sizeof(text), "%.2f ms  %.0f fps", static_cast<double>(ms),
                              ms > 0.0f ? static_cast<double>(1000.0f / ms) : 0.0);
                const ImVec2 tsize = ImGui::CalcTextSize(text);
                const ImVec2 pill_pad(8.0f * dpi, 4.0f * dpi);
                float px = p.x - tsize.x * 0.5f - pill_pad.x;
                px = std::clamp(px, card_min.x + 4.0f * dpi, card_max.x - tsize.x - pill_pad.x * 2.0f - 4.0f * dpi);
                const ImVec2 pill_min(px, card_min.y + 6.0f * dpi);
                const ImVec2 pill_max(px + tsize.x + pill_pad.x * 2.0f, pill_min.y + tsize.y + pill_pad.y * 2.0f);
                dl->AddRectFilled(pill_min, pill_max, to_u32(pal.raised, 0.96f), 6.0f * dpi);
                dl->AddRect(pill_min, pill_max, to_u32(pal.border), 6.0f * dpi);
                dl->AddText({pill_min.x + pill_pad.x, pill_min.y + pill_pad.y}, to_u32(pal.text), text);
            }
        }
        dl->PopClipRect();

        ImGui::Spacing();
        if (ImGui::BeginTable("##frame_stats", 3, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextColumn();
            stat("AVERAGE", average);
            ImGui::TableNextColumn();
            stat("BEST", history.best());
            ImGui::TableNextColumn();
            stat("WORST", history.worst());
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled("GPU");
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(gpu_name.data(), gpu_name.data() + gpu_name.size());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
}

} // namespace brezel::ui
