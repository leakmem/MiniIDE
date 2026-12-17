#pragma once
#include <filesystem>
#include <string>
#include <atomic>
#include <mutex>
#include <memory>

// The worker owns process handles; the UI exchanges text through this mailbox.
struct RunSession {
    std::mutex mutex;
    std::string log, input;
    std::atomic<bool> stop{false}, interactive{false}, eof{false};
    void publish(const std::string& text) { std::lock_guard<std::mutex> lock(mutex); log = text; }
};

struct BuildResult {
    std::string log;
    bool ok = false;
};

bool isCpp(const std::filesystem::path& path);
bool isPython(const std::filesystem::path& path);
std::filesystem::path locateGcc(const std::filesystem::path& preference = {});
std::filesystem::path locatePython(const std::filesystem::path& source,
                                   const std::filesystem::path& workspace,
                                   const std::filesystem::path& preference = {});
BuildResult buildFile(const std::filesystem::path& source,
                      const std::filesystem::path& workspace,
                      const std::filesystem::path& compiler,
                      const std::filesystem::path& python, bool run, const std::shared_ptr<RunSession>& session);
