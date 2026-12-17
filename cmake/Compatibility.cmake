# Keep downloaded repositories untouched. Adapt the older widgets in the build tree.
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/compat")
file(GLOB toggle_files "${toggle_SOURCE_DIR}/*.cpp" "${toggle_SOURCE_DIR}/*.h")
foreach(source IN LISTS toggle_files)
    get_filename_component(name "${source}" NAME)
    file(READ "${source}" code)
    string(REPLACE "ImGuiSelectableFlags_DontClosePopups" "ImGuiSelectableFlags_NoAutoClosePopups" code "${code}")
    string(REPLACE "ImGuiButtonFlags_Repeat" "ImGuiButtonFlags_None" code "${code}")
    string(REPLACE "g.LastItemData.InFlags" "g.LastItemData.ItemFlags" code "${code}")
    string(REPLACE "window->DC.ItemFlags" "g.CurrentItemFlags" code "${code}")
    string(REPLACE "ImGuiMod_Shortcut" "ImGuiMod_Ctrl" code "${code}")
    file(WRITE "${CMAKE_BINARY_DIR}/compat/${name}" "${code}")
endforeach()
file(READ "${ifd_SOURCE_DIR}/ImFileDialog.cpp" code)
string(REPLACE "<imgui/imgui.h>" "<imgui.h>" code "${code}")
string(REPLACE "<imgui/imgui_internal.h>" "<imgui_internal.h>" code "${code}")
string(REPLACE "ImGuiSelectableFlags_DontClosePopups" "ImGuiSelectableFlags_NoAutoClosePopups" code "${code}")
string(REPLACE "ImGuiCol_TabActive" "ImGuiCol_TabSelected" code "${code}")
string(REPLACE "ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x" "ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x" code "${code}")
string(REPLACE ", true, 2.0f);" ", 2.0f, ImDrawFlags_Closed);" code "${code}")
file(WRITE "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" "${code}")
# ImGui 1.92+ moved font size from ImFont to the active ImGui context.
file(READ "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" code)
string(REPLACE "ImGui::GetFont()->FontSize" "ImGui::GetFontSize()" code "${code}")
file(WRITE "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" "${code}")

# ImFileDialog stores preview textures as void*, while ImGui uses integer IDs.
file(READ "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" code)
string(REPLACE "entry.HasIconPreview ? entry.IconPreview : (ImTextureID)m_getIcon(entry.Path)"
    "entry.HasIconPreview ? (ImTextureID)entry.IconPreview : (ImTextureID)m_getIcon(entry.Path)" code "${code}")
file(WRITE "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" "${code}")

# Default to All Files for the general Open/Save dialogs, not just C++.
file(READ "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" code)
string(REPLACE "\t\t}\n\t}\n\tvoid* FileDialog::m_getIcon" "\t\t}\n\t\tif (filter.size() >= 2 && filter.substr(filter.size()-2) == \".*\" && !m_filterExtensions.empty()) m_filterSelection = m_filterExtensions.size()-1;\n\t}\n\tvoid* FileDialog::m_getIcon" code "${code}")
file(WRITE "${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp" "${code}")
