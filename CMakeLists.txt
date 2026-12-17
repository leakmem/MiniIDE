cmake_minimum_required(VERSION 3.24)
project(MiniIDE LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32)
    message(FATAL_ERROR "MiniIDE requires Windows (Win32 / Direct3D 11).")
endif()
enable_language(RC)
configure_file(src/miniide.rc.in "${CMAKE_BINARY_DIR}/miniide.rc" @ONLY)
include(FetchContent)
set(FETCHCONTENT_BASE_DIR "${CMAKE_BINARY_DIR}/deps")
function(dependency name repository revision)
    if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/${name}")
        set(${name}_SOURCE_DIR "${CMAKE_SOURCE_DIR}/third_party/${name}" PARENT_SCOPE)
    else()
        FetchContent_Declare(${name} GIT_REPOSITORY "${repository}" GIT_TAG "${revision}"
            GIT_SHALLOW TRUE SOURCE_DIR "${FETCHCONTENT_BASE_DIR}/${name}" SOURCE_SUBDIR _no_cmake_project)
        FetchContent_MakeAvailable(${name})
        set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
    endif()
endfunction()
dependency(imgui https://github.com/ocornut/imgui.git v1.93.1)
dependency(editor https://github.com/goossens/ImGuiColorTextEdit.git v1.93.1)
dependency(ifd https://github.com/dfranx/ImFileDialog.git main)
dependency(toggle https://github.com/cmdwtf/imgui_toggle.git main)
dependency(stb https://github.com/nothings/stb.git master)
include(cmake/Compatibility.cmake)
get_filename_component(imgui_parent "${imgui_SOURCE_DIR}" DIRECTORY)
add_library(widgets STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    ${editor_SOURCE_DIR}/TextEditor.cpp ${editor_SOURCE_DIR}/TextDiff.cpp
    ${CMAKE_BINARY_DIR}/compat/ImFileDialog.cpp
    ${CMAKE_BINARY_DIR}/compat/imgui_toggle.cpp
    ${CMAKE_BINARY_DIR}/compat/imgui_toggle_palette.cpp
    ${CMAKE_BINARY_DIR}/compat/imgui_toggle_presets.cpp
    ${CMAKE_BINARY_DIR}/compat/imgui_toggle_renderer.cpp)
target_include_directories(widgets PUBLIC "${imgui_SOURCE_DIR}" "${imgui_parent}"
    "${imgui_SOURCE_DIR}/backends" "${editor_SOURCE_DIR}" "${ifd_SOURCE_DIR}"
    "${CMAKE_BINARY_DIR}/compat" "${stb_SOURCE_DIR}")
target_compile_definitions(widgets PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(widgets PUBLIC d3d11 dxgi d3dcompiler dwmapi shell32 ole32 gdi32 user32 advapi32)
add_executable(MiniIDE WIN32 src/main.cpp src/ide.cpp src/build.cpp src/theme.cpp src/studio_ui.cpp "${CMAKE_BINARY_DIR}/miniide.rc")
target_link_libraries(MiniIDE PRIVATE widgets)
target_compile_definitions(MiniIDE PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(widgets PRIVATE /utf-8 /bigobj)
    target_compile_options(MiniIDE PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/EHsc>")
endif()
set_target_properties(MiniIDE PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_custom_command(TARGET MiniIDE POST_BUILD COMMAND ${CMAKE_COMMAND}
    -DSOURCE="${CMAKE_SOURCE_DIR}/examples" -DDEST="$<TARGET_FILE_DIR:MiniIDE>/examples"
    -P "${CMAKE_SOURCE_DIR}/cmake/SeedExamples.cmake")
