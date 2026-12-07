#pragma once
#include <plugin_sdk/PluginUi.h>

namespace merchant {
inline bool selectionCheckbox(const char* label, bool& selected) {
    const auto theme = PluginUi::Colors();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, ImGui::GetFontSize() >= 20.f ? 2.f : 1.5f);
    ImGui::PushStyleColor(ImGuiCol_Border, selected ? theme.Accent : theme.TextSecondary);
    const bool changed = ImGui::Checkbox(label, &selected);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    return changed;
}

inline void highlightSelectedRow() {
    auto tint = PluginUi::Colors().Accent;
    tint.w = .16f;
    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(tint));
}
}
