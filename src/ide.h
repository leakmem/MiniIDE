#pragma once
#include "build.h"
#include <TextEditor.h>
#include <array>
#include <future>
#include <memory>
#include <vector>
#include <map>
#include <chrono>

class IDE {
public:
    explicit IDE(ImFont* mono);
    ~IDE();
    void draw();
    void requestExit();
    bool quitting() const { return quit; }
private:
    struct Document {
        int id = 0;
        std::filesystem::path path;
        std::string name;
        std::string saved;
        TextEditor editor;
        bool dirty() const { return editor.GetText() != saved; }
    };
    enum class Dialog { none, open, folder, save, compiler, python };
    std::vector<std::unique_ptr<Document>> docs;
    struct FolderEntry { std::filesystem::path path; bool directory; };
    struct FolderCache { std::vector<FolderEntry> entries; std::chrono::steady_clock::time_point refreshed{}; };
    std::map<std::filesystem::path, FolderCache> folders;
    std::filesystem::path root;
    std::filesystem::path settingsPath;
    std::array<char, 2048> compiler{}, python{};
    ImFont* codeFont;
    int nextId = 1, activeId = 0, selectId = 0, closeId = 0, saveId = 0;
    Dialog dialog = Dialog::none;
    bool showExplorer = true, showOutput = true, autoSave = true;
    bool settings = false, about = false, quit = false;
    bool exitPrompt = false, closePrompt = false, overwritePrompt = false;
    bool runAfterSave = false, buildAfterSave = false;
    float fontSize = 17;
    float explorerWidth = 238, outputHeight = 208;
    std::filesystem::path overwritePath;
    std::string status = "Ready", output = "Build and program output will appear here.\n";
    std::shared_ptr<RunSession> session;
    std::future<BuildResult> task;
    std::array<char, 2048> terminalInput{};
    std::array<char, 256> quickQuery{};
    bool quickOpen = false, focusQuick = false, focusInput = false, scrollLog = false;
    std::vector<std::filesystem::path> quickFiles;
    void openQuick();
    void quickPalette();
    void activity();
    int resultState = 0;
    Document* active();
    Document* find(int id);
    void newFile(bool pythonFile = false, bool plainText = false);
    void openFile(const std::filesystem::path& path);
    void openDialog(Dialog type);
    void dialogs();
    void save(bool as = false);
    bool write(Document& doc, const std::filesystem::path& path);
    void completeSave(const std::filesystem::path& path);
    void closeDocument(int id);
    void erase(int id);
    void build(bool run);
    void startBuild(Document& doc, bool run);
    void pollBuild();
    void loadSettings();
    void storeSettings();
    void menu();
    void toolbar();
    void explorer();
    void tree(const std::filesystem::path& folder, int depth);
    void editor();
    void console();
    void footer();
    void modals();
    void shortcuts();
};
