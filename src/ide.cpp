#include "ide.h"
#include "theme.h"
#include "studio_ui.h"
#include <ImFileDialog.h>
#include <imgui_toggle.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>
#include <windows.h>
#include <shellapi.h>

namespace fs = std::filesystem;
namespace {
constexpr char filter[] = ".*,C++ {.cpp,.cc,.cxx,.h,.hpp,.c},Python {.py,.pyw},Text {.txt,.md,.json,.xml,.ini}";
constexpr char sample[] = "#include <iostream>\n\nint main()\n{\n    std::cout << \"Hello from MiniIDE!\\n\";\n    return 0;\n}\n";
std::string lower(std::string s) {
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    return s;
}
void setLanguage(TextEditor& edit, const fs::path& path) {
    if (isCpp(path) || path.extension() == ".h" || path.extension() == ".hpp")
        edit.SetLanguage(TextEditor::LookupLanguage("C++"));
    else if (isPython(path)) edit.SetLanguage(TextEditor::LookupLanguage("Python"));
    else edit.SetLanguage(TextEditor::LookupLanguageByExtension(lower(path.extension().u8string())));
}
void copyText(std::array<char, 2048>& dst, const std::string& src) {
    const auto n = std::min(src.size(), dst.size() - 1);
    std::memcpy(dst.data(), src.data(), n);
    dst[n] = '\0';
}
void label(const char* text) { ImGui::TextColored(theme::muted, "%s", text); }
void dividerAt(float x, float y, float h) {
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddLine({x, y}, {x, y + h}, ImGui::GetColorU32(ImGuiCol_Border));
}
}

IDE::IDE(ImFont* mono) : codeFont(mono) {
    wchar_t local[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
    settingsPath = n && n < 32768 ? fs::path(local) / "MiniIDE" / "settings.txt" : fs::path("miniide-settings.txt");
    copyText(compiler, "auto");
    copyText(python, "auto");
    loadSettings();
    std::error_code ec;
    root = fs::current_path(ec);
    wchar_t exe[32768]{};
    if (GetModuleFileNameW(nullptr, exe, 32768)) {
        auto examples = fs::path(exe).parent_path() / "examples";
        if (fs::is_directory(examples, ec)) {
            root = examples;
            if (fs::is_regular_file(root / "hello.cpp", ec)) openFile(root / "hello.cpp");
        }
    }
    if (docs.empty()) newFile();
}
IDE::~IDE() { if (session) session->stop = true; if (task.valid()) task.wait(); }
IDE::Document* IDE::find(int id) {
    for (auto& doc : docs) if (doc->id == id) return doc.get();
    return nullptr;
}
IDE::Document* IDE::active() { return find(activeId); }

void IDE::newFile(bool pythonFile, bool plainText) {
    auto doc = std::make_unique<Document>();
    doc->id = nextId++;
    doc->name = "untitled-" + std::to_string(doc->id) + (plainText ? ".txt" : pythonFile ? ".py" : ".cpp");
    setLanguage(doc->editor, fs::u8path(doc->name));
    theme::editor(doc->editor);
    doc->editor.SetText(plainText ? "" : pythonFile ? "print(\"Hello from MiniIDE!\")\n" : sample);
    activeId = selectId = doc->id;
    docs.push_back(std::move(doc));
    status = "New source file";
}
void IDE::openFile(const fs::path& path) {
    try {
        auto full = fs::weakly_canonical(path);
        for (auto& doc : docs) {
            if (!doc->path.empty() && doc->path == full) {
                activeId = selectId = doc->id;
                return;
            }
        }
        if (!fs::is_regular_file(full) || fs::file_size(full) > 1024 * 1024) {
            status = "Only text files up to 1 MB are supported";
            return;
        }
        std::ifstream in(full, std::ios::binary);
        if (!in) { status = "Unable to read file"; return; }
        std::string text((std::istreambuf_iterator<char>(in)), {});
        if (text.find('\0') != std::string::npos) { status = "Binary files are not supported"; return; }
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
        if (!text.empty() && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0)) { status = "Unsupported encoding: open a UTF-8 text file"; return; }
        auto doc = std::make_unique<Document>();
        doc->id = nextId++;
        doc->path = full;
        doc->name = full.filename().u8string();
        setLanguage(doc->editor, full);
        theme::editor(doc->editor);
        doc->editor.SetText(text);
        doc->saved = doc->editor.GetText();
        activeId = selectId = doc->id;
        docs.push_back(std::move(doc));
        status = "Opened " + full.filename().u8string();
    } catch (const std::exception& e) { status = e.what(); }
}
void IDE::openDialog(Dialog type) {
    if (dialog != Dialog::none) return;
    auto& fd = ifd::FileDialog::Instance();
    bool opened = false;
    const auto dir = root.u8string();
    switch (type) {
    case Dialog::open: opened = fd.Open("file", "Open file", filter, false, dir); break;
    case Dialog::folder: opened = fd.Open("folder", "Open folder", "", false, dir); break;
    case Dialog::save: opened = fd.Save("save", "Save file", filter, dir); break;
    case Dialog::compiler: opened = fd.Open("compiler", "Locate g++.exe", "Executable {.exe},.*"); break;
    case Dialog::python: opened = fd.Open("python", "Locate python.exe", "Executable {.exe},.*"); break;
    default: break;
    }
    if (opened) dialog = type;
}
void IDE::dialogs() {
    if (dialog == Dialog::none) return;
    auto& fd = ifd::FileDialog::Instance();
    const char* key = dialog == Dialog::open ? "file" : dialog == Dialog::folder ? "folder" : dialog == Dialog::save ? "save" : dialog == Dialog::python ? "python" : "compiler";
    if (!fd.IsDone(key)) return;
    auto type = dialog;
    auto path = fd.HasResult() ? fd.GetResult() : fs::path{};
    fd.Close();
    dialog = Dialog::none;
    if (path.empty()) { if (type == Dialog::save) buildAfterSave = runAfterSave = false; return; }
    switch (type) {
    case Dialog::open: openFile(path); break;
    case Dialog::folder: root = path; folders.clear(); showExplorer = true; break;
    case Dialog::save: {
        if (path.extension().empty()) {
            if (auto* doc = find(saveId)) path += fs::u8path(doc->name).extension();
        }
        std::error_code ec;
        auto* doc = find(saveId);
        if (fs::exists(path, ec) && (!doc || path != doc->path)) {
            overwritePath = path;
            overwritePrompt = true;
        } else completeSave(path);
        break;
    }
    case Dialog::compiler: copyText(compiler, path.u8string()); storeSettings(); settings = true; break;
    case Dialog::python: copyText(python, path.u8string()); storeSettings(); settings = true; break;
    default: break;
    }
}
void IDE::save(bool as) {
    auto* doc = active();
    if (!doc) return;
    if (as || doc->path.empty()) { saveId = doc->id; openDialog(Dialog::save); }
    else write(*doc, doc->path);
}
bool IDE::write(Document& doc, const fs::path& path) {
    try {
        auto full = fs::weakly_canonical(path);
        for (auto& other : docs) if (other.get() != &doc && other->path == full) {
            status = "That file is already open in another tab"; return false;
        }
        auto text = doc.editor.GetText();
        std::ofstream out(full, std::ios::binary | std::ios::trunc);
        if (!out) { status = "Cannot write file"; return false; }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out) { status = "Write failed"; return false; }
        doc.path = full; doc.name = full.filename().u8string(); doc.saved = std::move(text);
        setLanguage(doc.editor, full);
        folders.erase(full.parent_path());
        status = "Saved " + doc.name;
        return true;
    } catch (const std::exception& e) { status = e.what(); return false; }
}
void IDE::completeSave(const fs::path& path) {
    auto* doc = find(saveId);
    if (doc && write(*doc, path) && buildAfterSave) startBuild(*doc, runAfterSave);
    buildAfterSave = runAfterSave = false;
}
void IDE::closeDocument(int id) {
    auto* doc = find(id);
    if (!doc) return;
    if (doc->dirty()) { closeId = id; closePrompt = true; }
    else erase(id);
}
void IDE::erase(int id) {
    docs.erase(std::remove_if(docs.begin(), docs.end(), [id](auto& d) { return d->id == id; }), docs.end());
    if (activeId == id) activeId = selectId = docs.empty() ? 0 : docs.back()->id;
}
void IDE::requestExit() {
    if (task.valid()) { if (session) session->stop = true; status = "Stopping current process; close again when finished"; return; }
    if (dialog != Dialog::none) return;
    if (std::any_of(docs.begin(), docs.end(), [](const auto& d) { return d->dirty(); })) exitPrompt = true;
    else quit = true;
}
void IDE::build(bool run) {
    if (task.valid()) return;
    auto* doc = active();
    if (!doc) return;
    if (doc->path.empty()) {
        buildAfterSave = true; runAfterSave = run; save(); return;
    }
    if (doc->dirty()) {
        if (!autoSave) { status = "Save the file before building (Ctrl+S)"; return; }
        if (!write(*doc, doc->path)) return;
    }
    startBuild(*doc, run);
}
void IDE::startBuild(Document& doc, bool run) {
    if (!isCpp(doc.path) && !isPython(doc.path)) { status = "Select a C++ or Python source file"; return; }
    if (task.valid()) return;
    auto path = doc.path;
    auto gcc = fs::u8path(compiler.data());
    auto py = fs::u8path(python.data());
    auto workspace = root;
    output = "Building " + doc.name + "...\n";
    status = "Building..."; resultState = 0; showOutput = true;
    session = std::make_shared<RunSession>();
    terminalInput.fill(0); scrollLog = true; focusInput = true;
    task = std::async(std::launch::async, [path, workspace, gcc, py, run, current=session] {
        return buildFile(path, workspace, gcc, py, run, current);
    });
}
void IDE::pollBuild() {
    if (!task.valid()) return;
    if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        std::lock_guard<std::mutex> lock(session->mutex);
        if (!session->log.empty() && output != session->log) { output = session->log; scrollLog = true; }
        return;
    }
    auto result = task.get();
    output = std::move(result.log);
    session.reset(); scrollLog = true;
    resultState = result.ok ? 1 : -1;
    status = result.ok ? "Finished" : "Build or run failed";
}
void IDE::loadSettings() {
    std::ifstream in(settingsPath);
    std::string path;
    if (std::getline(in, path) && !path.empty()) copyText(compiler, path);
    in >> showExplorer >> showOutput >> autoSave >> fontSize;
    fontSize = std::clamp(fontSize, 13.f, 24.f);
    in.ignore(4096, '\n');
    if (std::getline(in, path) && !path.empty()) copyText(python, path);
}
void IDE::storeSettings() {
    std::error_code ec;
    if (settingsPath.has_parent_path()) fs::create_directories(settingsPath.parent_path(), ec);
    std::ofstream out(settingsPath);
    out << compiler.data() << '\n' << showExplorer << ' ' << showOutput << ' ' << autoSave << ' ' << fontSize << '\n' << python.data() << '\n';
}
void IDE::shortcuts() {
    if (dialog != Dialog::none || settings || about || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
    if (ImGui::GetIO().KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_N, false)) newFile();
        if (ImGui::IsKeyPressed(ImGuiKey_O, false)) openDialog(Dialog::open);
        if (ImGui::IsKeyPressed(ImGuiKey_S, false)) save(ImGui::GetIO().KeyShift);
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) closeDocument(activeId);
        if (ImGui::IsKeyPressed(ImGuiKey_P, false)) openQuick();
        if (ImGui::IsKeyPressed(ImGuiKey_B, false)) { showExplorer = !showExplorer; storeSettings(); }
        if (ImGui::IsKeyPressed(ImGuiKey_GraveAccent, false)) { showOutput = !showOutput; storeSettings(); }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) build(false);
    if (!ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_F5, false)) build(true);
    if (ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_F5, false) && session) session->stop = true;
}
void IDE::menu() {
    using studio::Icon;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::bar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, 8});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5, 6});
    ImGui::BeginChild("topbar", {0, 48}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    auto p = ImGui::GetCursorScreenPos();
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p,{p.x+32,p.y+32},IM_COL32(40,66,106,255),8);
    studio::icon(dl,Icon::brand,{p.x+16,p.y+16},IM_COL32(167,202,255,255),15);
    dl->AddText({p.x+42,p.y+2},IM_COL32(235,240,249,255),"MiniIDE");
    dl->AddText({p.x+42,p.y+17},IM_COL32(125,143,169,255),"STUDIO");
    ImGui::Dummy({110,32}); ImGui::SameLine(0,12);
    auto menuButton = [](const char* name, const char* popup) {
        if (studio::nav(name)) ImGui::OpenPopup(popup);
        auto pos=ImGui::GetItemRectMin(); pos.y=ImGui::GetItemRectMax().y+4;
        ImGui::SetNextWindowPos(pos,ImGuiCond_Appearing);
        return ImGui::BeginPopup(popup);
    };
    if (menuButton("File","file-menu")) {
        if (ImGui::MenuItem("New C++ file", "Ctrl+N")) newFile();
        if (ImGui::MenuItem("New Python file")) newFile(true);
        if (ImGui::MenuItem("New text file")) newFile(false,true);
        if (ImGui::MenuItem("Open file...", "Ctrl+O")) openDialog(Dialog::open);
        if (ImGui::MenuItem("Open folder...")) openDialog(Dialog::folder);
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S", false, active()!=nullptr)) save();
        if (ImGui::MenuItem("Save as...", "Ctrl+Shift+S", false, active()!=nullptr)) save(true);
        if (ImGui::MenuItem("Close tab", "Ctrl+W", false, active()!=nullptr)) closeDocument(activeId);
        ImGui::Separator(); if (ImGui::MenuItem("Exit")) requestExit();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (menuButton("Edit","edit-menu")) {
        if (auto* doc=active()) {
            if (ImGui::MenuItem("Undo","Ctrl+Z",false,doc->editor.CanUndo())) doc->editor.Undo();
            if (ImGui::MenuItem("Redo","Ctrl+Y",false,doc->editor.CanRedo())) doc->editor.Redo();
            ImGui::Separator();
            if (ImGui::MenuItem("Cut","Ctrl+X")) doc->editor.Cut();
            if (ImGui::MenuItem("Copy","Ctrl+C")) doc->editor.Copy();
            if (ImGui::MenuItem("Paste","Ctrl+V")) doc->editor.Paste();
            if (ImGui::MenuItem("Select all","Ctrl+A")) doc->editor.SelectAll();
            if (ImGui::MenuItem("Find / replace","Ctrl+F")) doc->editor.OpenFindReplaceWindow();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (menuButton("Build","build-menu")) {
        if (ImGui::MenuItem("Build / check","F7",false,active()&&!task.valid())) build(false);
        if (ImGui::MenuItem("Build and run","F5",false,active()&&!task.valid())) build(true);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (menuButton("View","view-menu")) {
        if (ImGui::MenuItem("Explorer",nullptr,&showExplorer)) storeSettings();
        if (ImGui::MenuItem("Output",nullptr,&showOutput)) storeSettings();
        if (ImGui::MenuItem("Settings")) settings=true;
        if (ImGui::MenuItem("About")) about=true;
        ImGui::EndPopup();
    }
    if (ImGui::GetWindowWidth() >= 1200) {
        ImGui::SameLine(ImGui::GetWindowWidth()/2-135);
        if (studio::button("quick-top", Icon::search, "Go to file...     Ctrl+P", "Quick open", 250)) openQuick();
    }
    ImGui::SameLine(ImGui::GetWindowWidth()-47);
    if (studio::button("settings",Icon::settings,"","Settings",32)) settings=true;
    ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
    studio::line();
}
void IDE::toolbar() {
    using studio::Icon;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::bar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{12,5});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{6,0});
    ImGui::BeginChild("actions",{0,42},ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
    if(studio::button("new",Icon::file,"","New file (Ctrl+N)",34)) ImGui::OpenPopup("new-document");
    if(ImGui::BeginPopup("new-document")) {
        if(ImGui::MenuItem("C++ source (.cpp)")) newFile();
        if(ImGui::MenuItem("Python script (.py)")) newFile(true);
        if(ImGui::MenuItem("Plain text (.txt)")) newFile(false,true);
        ImGui::EndPopup();
    }
    ImGui::SameLine(); if(studio::button("open",Icon::folder,"","Open file (Ctrl+O)",34)) openDialog(Dialog::open);
    ImGui::SameLine(); ImGui::BeginDisabled(!active());
    if(studio::button("save",Icon::save,"","Save (Ctrl+S)",34)) save();
    ImGui::EndDisabled();
    ImGui::SameLine(0,16); ImGui::AlignTextToFramePadding();
    auto project = root.filename().u8string(); if(project.empty()) project = root.u8string();
    if(project.size()>32) project = "Workspace";
    ImGui::TextColored(theme::muted,"WORKSPACE  /  %s",project.c_str());
    auto* doc=active();
    fs::path path=doc ? (doc->path.empty()?fs::u8path(doc->name):doc->path) : fs::path{};
    bool py=isPython(path), runnable=doc&&(py||isCpp(path));
    ImGui::SameLine(ImGui::GetWindowWidth()-312); ImGui::AlignTextToFramePadding();
    label(py?"Python 3":isCpp(path)?"C++17":"Text");
    ImGui::SameLine(ImGui::GetWindowWidth()-224);
    ImGui::BeginDisabled(!runnable||task.valid());
    if(studio::button("build",Icon::build,py?"Check":"Build","F7",90)) build(false);
    ImGui::EndDisabled(); ImGui::SameLine();
    if(task.valid()) { if(studio::button("stop",Icon::stop,"Stop","Shift+F5",116,true) && session) session->stop=true; }
    else { ImGui::BeginDisabled(!runnable); if(studio::button("run",Icon::play,"Run","Build and run (F5)",116,true)) build(true); ImGui::EndDisabled(); }
    ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
    studio::line();
}
void IDE::activity() {
    using studio::Icon;
    ImGui::PushStyleColor(ImGuiCol_ChildBg,theme::bar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{7,9});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,10});
    ImGui::BeginChild("activity",{48,0},ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
    if(studio::button("files",Icon::explorer,"","Explorer (Ctrl+B)",34,false,showExplorer)) {showExplorer=!showExplorer;storeSettings();}
    if(studio::button("search",Icon::search,"","Quick open (Ctrl+P)",34)) openQuick();
    if(studio::button("terminal",Icon::terminal,"","Terminal / output",34,false,showOutput)) {showOutput=!showOutput;storeSettings();}
    if(studio::button("refresh",Icon::refresh,"","Refresh explorer",34)) {folders.clear();status="Explorer refreshed";}
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),ImGui::GetWindowHeight()-43));
    if(studio::button("preferences",Icon::settings,"","Settings",34)) settings=true;
    ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
}
void IDE::openQuick() {
    quickFiles.clear(); quickQuery.fill(0); focusQuick=true; quickOpen=true;
    std::error_code ec;
    size_t visited=0;
    for(fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end; !ec&&it!=end;it.increment(ec)) {
        auto path=it->path(); auto name=path.filename().u8string();
        std::error_code type;
        if(it->is_directory(type)) {
            if(name==".git"||name==".venv"||name=="venv"||name=="__pycache__"||name==".miniide"||name=="node_modules"||it.depth()>20) it.disable_recursion_pending();
        } else if(it->is_regular_file(type)) quickFiles.push_back(path);
        if(quickFiles.size()>=10000 || ++visited>=30000) break;
    }
    std::sort(quickFiles.begin(),quickFiles.end());
}
void IDE::quickPalette() {
    if(quickOpen) { ImGui::OpenPopup("Go to file"); quickOpen=false; }
    auto* vp=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->Pos.x+vp->Size.x/2,vp->Pos.y+90},ImGuiCond_Appearing,{.5f,0});
    ImGui::SetNextWindowSize({std::min(650.f,vp->Size.x-40),410},ImGuiCond_Appearing);
    if(ImGui::BeginPopupModal("Go to file",nullptr,ImGuiWindowFlags_NoResize)) {
        if(focusQuick) {ImGui::SetKeyboardFocusHere();focusQuick=false;}
        ImGui::SetNextItemWidth(-1);
        bool enter=ImGui::InputTextWithHint("##query","Type a file name or relative path...",quickQuery.data(),quickQuery.size(),ImGuiInputTextFlags_EnterReturnsTrue);
        auto query=lower(quickQuery.data()); fs::path chosen,first;
        ImGui::BeginChild("matches",{0,-38},ImGuiChildFlags_None);
        int count=0;
        for(auto& path:quickFiles) {
            auto relative=path.lexically_relative(root).u8string();
            if(lower(relative).find(query)==std::string::npos) continue;
            if(first.empty()) first=path;
            ImGui::PushID(path.u8string().c_str());
            if(ImGui::Selectable(relative.c_str(),false)) chosen=path;
            ImGui::PopID(); if(++count>=120) break;
        }
        if(!count) label("No matching files");
        ImGui::EndChild();
        if(enter&&!first.empty()) chosen=first;
        if(!chosen.empty()) {openFile(chosen);ImGui::CloseCurrentPopup();}
        if(ImGui::Button("Close")||ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
void IDE::tree(const fs::path& folder, int depth) {
    if (depth > 32) return;
    auto& cache = folders[folder];
    const auto now = std::chrono::steady_clock::now();
    if (cache.refreshed == std::chrono::steady_clock::time_point{} || now - cache.refreshed > std::chrono::seconds(2)) {
        std::error_code ec;
        cache.entries.clear();
        for (fs::directory_iterator it(folder,fs::directory_options::skip_permission_denied,ec),end; !ec && it!=end;it.increment(ec)) {
            std::error_code typeError;
            cache.entries.push_back({it->path(),it->is_directory(typeError)});
        }
        std::sort(cache.entries.begin(),cache.entries.end(),[](const auto& a,const auto& b) {
            return a.directory!=b.directory ? a.directory>b.directory : lower(a.path.filename().u8string())<lower(b.path.filename().u8string());
        });
        cache.refreshed=now;
    }
    auto& entries=cache.entries;
    for (auto& entry : entries) {
        auto path = entry.path;
        auto name = path.filename().u8string();
        ImGui::PushID(path.u8string().c_str());
        if (entry.directory) {
            if (ImGui::TreeNodeEx("folder", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", name.c_str())) {
                auto attrs=GetFileAttributesW(path.c_str());
                if (attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_REPARSE_POINT)) tree(path, depth + 1);
                else label("Linked directory");
                ImGui::TreePop();
            }
        } else {
            bool selected = active() && active()->path == path;
            if (ImGui::Selectable("##file-row",selected,0,{0,26})) openFile(path);
            auto a=ImGui::GetItemRectMin();
            auto* dl=ImGui::GetWindowDrawList();
            ImU32 color=isCpp(path)?IM_COL32(112,164,235,255):isPython(path)?IM_COL32(225,183,100,255):IM_COL32(132,148,169,255);
            studio::icon(dl,studio::Icon::file,{a.x+12,a.y+13},color,14);
            dl->AddText({a.x+26,a.y+(26-ImGui::GetFontSize())/2},ImGui::GetColorU32(ImGuiCol_Text),name.c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",path.u8string().c_str());
            if(ImGui::BeginPopupContextItem("file-context")) {
                if(ImGui::MenuItem("Open")) openFile(path);
                if(ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(path.u8string().c_str());
                if(ImGui::MenuItem("Open containing folder")) ShellExecuteW(nullptr,L"open",path.parent_path().c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                ImGui::EndPopup();
            }
        }
        ImGui::PopID();
    }
}
void IDE::explorer() {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6, 4});
    ImGui::BeginChild("explorer", {explorerWidth, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::SetCursorPosY(10); ImGui::AlignTextToFramePadding(); label("EXPLORER"); ImGui::SameLine(ImGui::GetWindowWidth() - 46);
    if (studio::button("folder",studio::Icon::folder,"","Open workspace folder",32)) openDialog(Dialog::folder);
    ImGui::Spacing();
    auto folder = root.filename().u8string();
    if (folder.empty()) folder = root.u8string();
    ImGui::TextUnformatted(folder.c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", root.u8string().c_str());
    ImGui::Separator();
    tree(root, 0);
    ImGui::EndChild();
    ImGui::PopStyleVar();
}
void IDE::editor() {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::bg);
    ImGui::BeginChild("workspace", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    int toClose = 0;
    if (docs.empty()) {
        ImGui::SetCursorPos({32, 38});
        ImGui::TextColored(theme::accent, "MiniIDE");
        ImGui::SetCursorPosX(32); label("Open a source file or start a new one.");
        ImGui::SetCursorPosX(32); if (ImGui::Button("New file")) newFile();
        ImGui::SameLine(); if (ImGui::Button("Open file...")) openDialog(Dialog::open);
    } else if (ImGui::BeginTabBar("documents", ImGuiTabBarFlags_Reorderable)) {
        for (auto& doc : docs) {
            std::string title = doc->name + "###doc" + std::to_string(doc->id);
            ImGuiTabItemFlags flags = doc->dirty() ? ImGuiTabItemFlags_UnsavedDocument : 0;
            if (selectId == doc->id) flags |= ImGuiTabItemFlags_SetSelected;
            bool open = true;
            if (ImGui::BeginTabItem(title.c_str(), &open, flags)) {
                activeId = doc->id;
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 12);
                auto breadcrumb=doc->path.empty()?std::string("Unsaved file"):doc->path.lexically_relative(root).u8string();
                if(breadcrumb.empty()||breadcrumb.rfind("..",0)==0) breadcrumb=doc->path.u8string();
                label(breadcrumb.c_str());
                if(ImGui::IsItemHovered()&&!doc->path.empty()) ImGui::SetTooltip("%s",doc->path.u8string().c_str());
                ImGui::Separator();
                ImGui::PushFont(codeFont, fontSize);
                ImGui::PushID(doc->id);
                doc->editor.Render("source", ImGui::GetContentRegionAvail());
                ImGui::PopID();
                ImGui::PopFont();
                ImGui::EndTabItem();
            }
            if (!open) toClose = doc->id;
        }
        ImGui::EndTabBar();
        selectId = 0;
    }
    ImGui::EndChild(); ImGui::PopStyleColor();
    if (toClose) closeDocument(toClose);
}
void IDE::console() {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 6});
    ImGui::BeginChild("console", {0, outputHeight}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::TextColored(theme::accent,"TERMINAL"); ImGui::SameLine(0,16);
    bool inputReady=session&&session->interactive&&!session->eof;
    if(task.valid()) label(inputReady?"Running / stdin available":"Working...");
    else if(resultState) ImGui::TextColored(resultState>0?theme::good:theme::bad,"%s",resultState>0?"Finished":"Failed / stopped");
    else label("Build / Run");
    ImGui::SameLine(std::max(340.f,ImGui::GetWindowWidth()-235));
    if(task.valid()&&ImGui::SmallButton("Stop")&&session) session->stop=true;
    if(task.valid()) ImGui::SameLine();
    if(ImGui::SmallButton("Copy")) ImGui::SetClipboardText(output.c_str());
    ImGui::SameLine(); if(ImGui::SmallButton("Clear")&&!task.valid()) {output.clear();resultState=0;}
    ImGui::SameLine(); if(ImGui::SmallButton("Close")) {showOutput=false;storeSettings();}
    ImGui::Separator();
    ImGui::BeginChild("log",{0,inputReady?-42.f:0.f},ImGuiChildFlags_None,ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(codeFont,15);
    ImGui::TextUnformatted(output.data(),output.data()+output.size());
    ImGui::PopFont(); if(scrollLog) {ImGui::SetScrollHereY(1);scrollLog=false;} ImGui::EndChild();
    if(inputReady) {
        if(focusInput) {ImGui::SetKeyboardFocusHere();focusInput=false;}
        ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x-145));
        bool send=ImGui::InputTextWithHint("##stdin","Program input (Enter to send)",terminalInput.data(),terminalInput.size(),ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(); if(ImGui::Button("Send")) send=true;
        ImGui::SameLine(); bool eof=ImGui::Button("EOF");
        if(send) {
            std::lock_guard<std::mutex> lock(session->mutex);
            if(session->input.size()<65536) {session->input+=terminalInput.data();session->input+='\n';terminalInput.fill(0);focusInput=true;}
        }
        if(eof) session->eof=true;
    }
    ImGui::EndChild(); ImGui::PopStyleVar();
}
void IDE::footer() {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::bar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12, 4});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 4});
    ImGui::BeginChild("status", {0, 28}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetCursorPosY(5);
    ImGui::TextColored(resultState < 0 ? theme::bad : theme::good, "%s", task.valid() ? "*" : "o");
    ImGui::SameLine(); ImGui::TextUnformatted(status.c_str());
    auto* doc = active();
    if (doc && ImGui::GetWindowWidth() > 610) {
        auto cursor=doc->editor.GetMainCursorPosition();
        ImGui::SameLine(ImGui::GetWindowWidth() - 310);
        auto syntax=doc->editor.GetLanguageName();
        ImGui::TextColored(theme::muted, "Ln %zu, Col %zu    UTF-8    %s",cursor.line+1,cursor.index+1,syntax=="None"?"Text":syntax.c_str());
    }
    ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
}
void IDE::modals() {
    if (settings) { ImGui::OpenPopup("Settings"); settings = false; }
    ImGui::SetNextWindowSize({540, 0}, ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        label("EDITOR"); ImGui::Separator();
        if (ImGui::Toggle("Show explorer", &showExplorer, ImGuiToggleFlags_Animated)) storeSettings();
        if (ImGui::Toggle("Show output panel", &showOutput, ImGuiToggleFlags_Animated)) storeSettings();
        if (ImGui::Toggle("Save before building", &autoSave, ImGuiToggleFlags_Animated)) storeSettings();
        ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Code font size", &fontSize, 13, 24, "%.0f px")) storeSettings();
        ImGui::Spacing(); label("TOOLCHAIN"); ImGui::Separator();
        ImGui::SetNextItemWidth(380);
        if (ImGui::InputText("##gcc", compiler.data(), compiler.size())) storeSettings();
        ImGui::SameLine(); if (ImGui::Button("Browse...")) { ImGui::CloseCurrentPopup(); openDialog(Dialog::compiler); }
        ImGui::TextWrapped("GCC: use auto to search PATH and common MinGW / MSYS2 folders.");
        ImGui::SetNextItemWidth(380);
        if (ImGui::InputText("##python", python.data(), python.size())) storeSettings();
        ImGui::SameLine(); if (ImGui::Button("Browse...##py")) { ImGui::CloseCurrentPopup(); openDialog(Dialog::python); }
        ImGui::TextWrapped("Python: auto checks .venv, venv, env, PATH and common installations.");
        if (ImGui::Button("Reset to automatic")) { copyText(compiler,"auto"); copyText(python,"auto"); storeSettings(); }
        ImGui::SameLine();
        if (ImGui::Button("Detect tools")) {
            auto* doc=active();
            auto gcc=locateGcc(fs::u8path(compiler.data()));
            auto py=locatePython(doc?doc->path:fs::path{},root,fs::u8path(python.data()));
            output="GCC: "+(gcc.empty()?std::string("Not found"):gcc.u8string())+"\nPython: "+(py.empty()?std::string("Not found"):py.u8string())+"\n";
            showOutput=true; resultState=0; status="Toolchain detection complete"; storeSettings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::Spacing(); if (ImGui::Button("Done", {100, 0})) { storeSettings(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (about) { ImGui::OpenPopup("About MiniIDE"); about = false; }
    if (ImGui::BeginPopupModal("About MiniIDE", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(theme::accent, "MiniIDE");
        ImGui::TextUnformatted("A lightweight C++ and Python workspace for Windows.");
        label("C++17 · Dear ImGui · Direct3D 11");
        ImGui::Separator();
        ImGui::TextUnformatted("ImGuiColorTextEdit / goossens\nImFileDialog / dfranx\nimgui_toggle / cmdwtf");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (closePrompt) { ImGui::OpenPopup("Unsaved file"); closePrompt = false; }
    if (ImGui::BeginPopupModal("Unsaved file", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        auto* doc = find(closeId);
        ImGui::Text("Discard changes to %s?", doc ? doc->name.c_str() : "file");
        if (ImGui::Button("Discard", {100,0})) { erase(closeId); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(); if (ImGui::Button("Keep editing", {120,0})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (exitPrompt) { ImGui::OpenPopup("Exit MiniIDE"); exitPrompt = false; }
    if (ImGui::BeginPopupModal("Exit MiniIDE", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("There are unsaved documents. Exit without saving?");
        if (ImGui::Button("Discard and exit")) { quit = true; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (overwritePrompt) { ImGui::OpenPopup("Replace file?"); overwritePrompt = false; }
    if (ImGui::BeginPopupModal("Replace file?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Replace %s?", overwritePath.filename().u8string().c_str());
        if (ImGui::Button("Replace")) { completeSave(overwritePath); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(); if (ImGui::Button("Cancel")) { buildAfterSave = runAfterSave = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}
void IDE::draw() {
    pollBuild();
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos); ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0,0});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0,0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("MiniIDE workspace", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(3);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0,0});
    shortcuts(); menu(); toolbar();
    float h = ImGui::GetContentRegionAvail().y - 28;
    if (showOutput) { outputHeight=std::clamp(outputHeight,130.f,std::max(130.f,h-155)); h -= outputHeight+5; }
    ImGui::BeginChild("main", {0, std::max(100.f,h)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    activity(); ImGui::SameLine(0,0);
    if (showExplorer) {
        explorerWidth = std::clamp(explorerWidth, 150.f, std::max(150.f, ImGui::GetWindowWidth() - 350));
        explorer(); ImGui::SameLine(0,0);
        auto p = ImGui::GetCursorScreenPos();
        dividerAt(p.x+2, p.y, ImGui::GetContentRegionAvail().y);
        ImGui::InvisibleButton("splitter", {5, ImGui::GetContentRegionAvail().y});
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsItemActive()) explorerWidth += ImGui::GetIO().MouseDelta.x;
        ImGui::SameLine(0,0);
    }
    editor(); ImGui::EndChild();
    if (showOutput) {
        ImGui::InvisibleButton("output-split",{ImGui::GetContentRegionAvail().x,5});
        if(ImGui::IsItemHovered()||ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if(ImGui::IsItemActive()) outputHeight-=ImGui::GetIO().MouseDelta.y;
        console();
    }
    footer();
    ImGui::PopStyleVar();
    dialogs(); modals(); quickPalette();
    ImGui::End();
}
