#include "brezel/editor/panels.hpp"

#include "brezel/ui/icons.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <string>
#include <vector>

// The console drawn as a terminal: fixed-width type on a darker surface, a stamp and a level tag on every line, and a
// prompt at the bottom that runs editor commands.

namespace brezel::editor {

namespace {

constexpr usize kMaxVisibleLines = 600; // older lines stay in the buffer but are not laid out

ImVec4 colour(const float* c, float alpha = 1.0f) { return {c[0], c[1], c[2], c[3] * alpha}; }

const char* tag(LogLevel level) {
    switch (level) {
    case LogLevel::trace: return "TRC";
    case LogLevel::info: return "INF";
    case LogLevel::warn: return "WRN";
    case LogLevel::error: return "ERR";
    }
    return "   ";
}

const float* level_tint(LogLevel level) {
    const auto& p = ui::palette();
    switch (level) {
    case LogLevel::error: return p.danger;
    case LogLevel::warn: return p.warning;
    case LogLevel::info: return p.accent;
    case LogLevel::trace: return p.text_dim;
    }
    return p.text;
}

// Lines the user typed (the echo) and what the commands answer are shown like a shell session, not like log lines.
bool is_shell_line(const ConsoleLine& line) { return line.category == "term" || line.category == "cmd"; }

struct Filters {
    bool info = true;
    bool warn = true;
    bool error = true;
    bool shows(LogLevel level) const {
        return level == LogLevel::error ? error : level == LogLevel::warn ? warn : info;
    }
};

// A pill-shaped toggle: filled with its tint while on, just text while off.
bool chip(const char* label, bool& on, const float* tint) {
    const ui::Palette& p = ui::palette();
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    ImGui::PushStyleColor(ImGuiCol_Button, on ? colour(tint, 0.16f) : colour(p.raised, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour(tint, 0.26f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colour(tint, 0.34f));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? colour(tint) : colour(p.text_dim));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * dpi, 3.0f * dpi));
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    if (pressed) on = !on;
    return pressed;
}

// A button with no fill until hovered, for secondary actions.
bool ghost_button(const char* label) {
    const ui::Palette& p = ui::palette();
    ImGui::PushStyleColor(ImGuiCol_Button, colour(p.raised, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, colour(p.text_dim));
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(2);
    return pressed;
}

struct PromptState {
    char buffer[256] = {};
    std::vector<std::string> history;
    int position = -1; // index into history while browsing with the arrow keys, -1 when typing fresh text
    bool refocus = false;
};

int prompt_callback(ImGuiInputTextCallbackData* data) {
    auto& state = *static_cast<PromptState*>(data->UserData);
    if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || state.history.empty()) return 0;

    const int before = state.position;
    const int last = static_cast<int>(state.history.size()) - 1;
    if (data->EventKey == ImGuiKey_UpArrow) state.position = state.position < 0 ? last : std::max(state.position - 1, 0);
    else if (data->EventKey == ImGuiKey_DownArrow) state.position = state.position < 0 ? -1 : (state.position >= last ? -1 : state.position + 1);

    if (before != state.position) {
        data->DeleteChars(0, data->BufTextLen);
        if (state.position >= 0) data->InsertChars(0, state.history[static_cast<usize>(state.position)].c_str());
    }
    return 0;
}

std::string format_line(const ConsoleLine& line) {
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%8.3f", line.seconds);
    if (is_shell_line(line)) return line.message;
    return std::string(stamp) + "  " + tag(line.level) + "  " + line.category + "  " + line.message;
}

} // namespace

void draw_console(Editor& editor) {
    const ui::Palette& pal = ui::palette();
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    static Filters filters;
    static PromptState prompt;
    static u64 last_revision = 0;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour(pal.terminal));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * dpi, 8.0f * dpi));
    const std::string title = std::string(ui::icon::terminal) + "  Console###console";
    if (ImGui::Begin(title.c_str())) {
        usize infos = 0;
        usize warns = 0;
        usize errors = 0;
        editor.console.visit([&](const ConsoleLine& line) {
            if (is_shell_line(line)) return;
            (line.level == LogLevel::error ? errors : line.level == LogLevel::warn ? warns : infos)++;
        });

        // Toolbar: filters on the left, actions on the right.
        char label[32];
        std::snprintf(label, sizeof(label), "Info  %zu", static_cast<size_t>(infos));
        chip(label, filters.info, pal.accent);
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Warnings  %zu", static_cast<size_t>(warns));
        chip(label, filters.warn, pal.warning);
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Errors  %zu", static_cast<size_t>(errors));
        chip(label, filters.error, pal.danger);

        const float actions_width = ImGui::CalcTextSize("Copy").x + ImGui::CalcTextSize("Clear").x +
                                    ImGui::GetStyle().FramePadding.x * 4.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - actions_width);
        const bool copy = ghost_button("Copy");
        ImGui::SameLine();
        if (ghost_button("Clear")) editor.console.clear();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // The scrollback.
        const float prompt_height = ImGui::GetFrameHeight() + 10.0f * dpi;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        if (ImGui::BeginChild("##term_lines", ImVec2(0.0f, -prompt_height), ImGuiChildFlags_None,
                              ImGuiWindowFlags_HorizontalScrollbar)) {
            ui::push_monospace_font();
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 2.0f * dpi));

            usize matching = 0;
            editor.console.visit([&](const ConsoleLine& line) { matching += (is_shell_line(line) || filters.shows(line.level)) ? 1 : 0; });
            usize skip = matching > kMaxVisibleLines ? matching - kMaxVisibleLines : 0;

            std::string copied;
            editor.console.visit([&](const ConsoleLine& line) {
                if (!is_shell_line(line) && !filters.shows(line.level)) return;
                if (copy) copied += format_line(line) + "\n";
                if (skip > 0) {
                    --skip;
                    return;
                }

                ImGui::PushTextWrapPos(0.0f);
                if (line.category == "term") {
                    ImGui::TextColored(colour(pal.accent), "%s", line.message.c_str()); // what was typed, with its "> "
                } else if (line.category == "cmd") {
                    // Command output; a failed command is shown in the error colours.
                    const bool loud = line.level == LogLevel::warn || line.level == LogLevel::error;
                    ImGui::TextColored(loud ? colour(level_tint(line.level)) : colour(pal.text, 0.9f), "%s",
                                       line.message.c_str());
                } else {
                    ImGui::TextColored(colour(pal.text_dim, 0.75f), "%8.3f", line.seconds);
                    ImGui::SameLine(0.0f, 0.0f);
                    ImGui::TextColored(colour(level_tint(line.level)), "  %s  ", tag(line.level));
                    ImGui::SameLine(0.0f, 0.0f);
                    ImGui::TextColored(colour(pal.text_dim), "%-6s  ", line.category.c_str());
                    ImGui::SameLine(0.0f, 0.0f);
                    // Warnings and errors colour the whole message so they cannot be missed while scrolling.
                    const bool loud = line.level == LogLevel::warn || line.level == LogLevel::error;
                    ImGui::TextColored(loud ? colour(level_tint(line.level), 0.95f) : colour(pal.text, 0.92f), "%s",
                                       line.message.c_str());
                }
                ImGui::PopTextWrapPos();
            });
            if (copy) ImGui::SetClipboardText(copied.c_str());

            // Follow new output, unless the user scrolled up to read something.
            const u64 revision = editor.console.revision();
            if (revision != last_revision && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 6.0f * dpi)
                ImGui::SetScrollHereY(1.0f);
            last_revision = revision;

            ImGui::PopStyleVar();
            ui::pop_monospace_font();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // The prompt.
        ImGui::Separator();
        ImGui::Spacing();
        ui::push_monospace_font();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colour(pal.accent), ">");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (prompt.refocus) {
            ImGui::SetKeyboardFocusHere();
            prompt.refocus = false;
        }
        const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory;
        if (ImGui::InputTextWithHint("##term_input", "type a command, or 'help'", prompt.buffer, sizeof(prompt.buffer), flags,
                                     prompt_callback, &prompt)) {
            const std::string line = prompt.buffer;
            prompt.buffer[0] = '\0';
            prompt.position = -1;
            prompt.refocus = true; // keep typing after pressing Enter
            if (!line.empty()) {
                prompt.history.push_back(line);
                editor.run_command(line);
            }
        }
        ImGui::PopStyleColor(3);
        ui::pop_monospace_font();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

} // namespace brezel::editor
