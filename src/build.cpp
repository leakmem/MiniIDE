#include "build.h"
#include <windows.h>
#include <fstream>
#include <iterator>
#include <vector>
#include <algorithm>
#include <cwchar>

namespace fs = std::filesystem;
namespace {
struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle() = default;
    explicit Handle(HANDLE h) : value(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

std::wstring quote(const std::wstring& arg) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') { ++slashes; continue; }
        result.append(ch == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        slashes = 0;
        result += ch;
    }
    result.append(2 * slashes, L'\\');
    return result + L'"';
}

std::string readLog(const fs::path& path) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file.value == INVALID_HANDLE_VALUE) return {};
    std::string text(512 * 1024, '\0');
    DWORD read = 0;
    if (!ReadFile(file.value, text.data(), static_cast<DWORD>(text.size()), &read, nullptr)) return {};
    text.resize(read);
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file.value, &size) && size.QuadPart > read) text += "\n[Output truncated]\n";
    return text;
}

std::vector<wchar_t> processEnvironment(const fs::path& bin) {
    std::vector<wchar_t> result;
    auto* raw = GetEnvironmentStringsW();
    if (!raw) return result;
    bool foundPath = false;
    for (const wchar_t* item = raw; *item; item += std::wcslen(item) + 1) {
        std::wstring entry(item);
        if (_wcsnicmp(item, L"PATH=", 5) == 0) {
            entry = L"PATH=" + bin.wstring() + L";" + entry.substr(5);
            foundPath = true;
        }
        result.insert(result.end(), entry.begin(), entry.end());
        result.push_back(L'\0');
    }
    FreeEnvironmentStringsW(raw);
    if (!foundPath) {
        auto entry = L"PATH=" + bin.wstring();
        result.insert(result.end(),entry.begin(),entry.end());
        result.push_back(L'\0');
    }
    result.push_back(L'\0');
    return result;
}

int process(const fs::path& executable, const std::vector<std::wstring>& args,
            const fs::path& directory, const fs::path& logFile, DWORD timeout,
            std::string& log, const std::shared_ptr<RunSession>& session, bool interactive = false, const fs::path& toolBin = {}) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle output(CreateFileW(logFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    Handle input, writer;
    if (session->stop) { log += "Process stopped.\n"; return 130; }
    if (interactive) {
        // A nonblocking byte-mode named pipe avoids hanging if the program never reads stdin.
        static std::atomic<unsigned> serial{0};
        auto name = L"\\\\.\\pipe\\MiniIDE-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++serial);
        writer.value = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT, 1, 65536, 0, 0, nullptr);
        if (writer.value != INVALID_HANDLE_VALUE) {
            input.value = CreateFileW(name.c_str(), GENERIC_READ, 0, &sa, OPEN_EXISTING, 0, nullptr);
            ConnectNamedPipe(writer.value, nullptr);
        }
    } else {
        input.value = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (output.value == INVALID_HANDLE_VALUE || input.value == INVALID_HANDLE_VALUE) {
        log += "Cannot open process streams.\n";
        return -1;
    }
    std::wstring command = quote(executable.wstring());
    for (const auto& arg : args) command += L" " + quote(arg);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = output.value;
    si.hStdInput = input.value;
    PROCESS_INFORMATION pi{};
    auto environment = processEnvironment(toolBin.empty() ? executable.parent_path() : toolBin);
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                        environment.empty() ? nullptr : environment.data(), directory.c_str(), &si, &pi)) {
        log += "Cannot start process (Windows error " + std::to_string(GetLastError()) + ").\n";
        return -1;
    }
    Handle child(pi.hProcess), thread(pi.hThread), job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job.value || !SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limit, sizeof(limit)) ||
        !AssignProcessToJobObject(job.value, child.value)) {
        TerminateProcess(child.value, 1);
        WaitForSingleObject(child.value, INFINITE);
        log += "Cannot create a process job.\n";
        return -1;
    }
    CloseHandle(input.value); input.value = INVALID_HANDLE_VALUE;
    session->interactive = interactive;
    ResumeThread(thread.value);
    DWORD code = 1;
    const auto started = GetTickCount64();
    std::string pending;
    for (;;) {
        DWORD wait = WaitForSingleObject(child.value, 40);
        if (wait == WAIT_OBJECT_0) { GetExitCodeProcess(child.value, &code); break; }
        if (session->stop || wait == WAIT_FAILED || (timeout && GetTickCount64()-started >= timeout)) {
            code = session->stop ? 130 : 124;
            TerminateJobObject(job.value, code);
            WaitForSingleObject(child.value, INFINITE);
            log += session->stop ? "\nProcess stopped.\n" : "\nProcess timed out.\n";
            break;
        }
        if (interactive && writer.value != INVALID_HANDLE_VALUE) {
            {
                std::lock_guard<std::mutex> lock(session->mutex);
                if (pending.size() < 65536) { pending += session->input; session->input.clear(); }
            }
            if (!pending.empty()) {
                DWORD written = 0;
                if (WriteFile(writer.value, pending.data(), static_cast<DWORD>(pending.size()), &written, nullptr))
                    pending.erase(0, written);
                else if (GetLastError() == ERROR_NO_DATA || GetLastError() == ERROR_BROKEN_PIPE) {
                    CloseHandle(writer.value); writer.value = INVALID_HANDLE_VALUE;
                }
            }
            if (session->eof && pending.empty() && writer.value != INVALID_HANDLE_VALUE) {
                CloseHandle(writer.value); writer.value = INVALID_HANDLE_VALUE;
            }
        }
        session->publish(log + readLog(logFile));
    }
    session->interactive = false;
    TerminateJobObject(job.value, code);
    CloseHandle(output.value);
    output.value = INVALID_HANDLE_VALUE;
    log += readLog(logFile);
    return static_cast<int>(code);
}

std::wstring env(const wchar_t* name) {
    wchar_t buffer[32768]{};
    DWORD n = GetEnvironmentVariableW(name, buffer, 32768);
    return n && n < 32768 ? std::wstring(buffer, n) : L"";
}
bool fileExists(const fs::path& path) {
    std::error_code ec;
    return !path.empty() && fs::is_regular_file(path, ec);
}
fs::path fromPath(const wchar_t* name) {
    auto paths = env(L"PATH");
    size_t start = 0;
    while (start < paths.size()) {
        size_t end = paths.find(L';', start);
        auto part = paths.substr(start, end == std::wstring::npos ? end : end-start);
        if (part.size() >= 2 && part.front() == L'"' && part.back() == L'"') part = part.substr(1,part.size()-2);
        fs::path dir(part);
        if (dir.is_absolute() && fileExists(dir/name)) {
            // Avoid the Microsoft Store's uninstalled Python alias.
            if (dir.filename() != L"WindowsApps") return dir/name;
        }
        if (end == std::wstring::npos) break;
        start = end+1;
    }
    return {};
}
fs::path explicitPath(const fs::path& path, const wchar_t* defaultName) {
    if (path.empty() || path == L"auto" || path == defaultName) return {};
    if (path.is_absolute() && fileExists(path)) return path;
    if (!path.has_parent_path()) return fromPath(path.c_str());
    return {};
}
std::string extension(const fs::path& path) {
    auto ext=path.extension().u8string();
    for (auto& ch:ext) if (ch>='A' && ch<='Z') ch+='a'-'A';
    return ext;
}
fs::path envPath(const wchar_t* name, const fs::path& suffix) {
    auto base=env(name);
    return base.empty() ? fs::path{} : fs::path(base)/suffix;
}

}

bool isCpp(const fs::path& path) {
    auto ext=extension(path);
    return ext==".cpp" || ext==".cc" || ext==".cxx" || ext==".c";
}
bool isPython(const fs::path& path) {
    auto ext=extension(path);
    return ext==".py" || ext==".pyw";
}
fs::path locateGcc(const fs::path& preference) {
    if (!preference.empty() && preference != L"auto" && preference != L"g++.exe") return explicitPath(preference,L"g++.exe");
    if (auto p=fromPath(L"g++.exe"); !p.empty()) return p;
    for (auto p:{envPath(L"MINGW_HOME",L"bin/g++.exe"),envPath(L"MSYS2_ROOT",L"ucrt64/bin/g++.exe"),
                 envPath(L"MSYS2_ROOT",L"mingw64/bin/g++.exe"),envPath(L"USERPROFILE",L"scoop/apps/gcc/current/bin/g++.exe"),
                 envPath(L"ProgramData",L"chocolatey/lib/mingw/tools/install/mingw64/bin/g++.exe")}) if(fileExists(p)) return p;
    for(wchar_t drive=L'C';drive<=L'Z';++drive) {
        std::wstring base{drive,L':',L'\\'};
        if(GetDriveTypeW(base.c_str())!=DRIVE_FIXED) continue;
        for(auto rel:{L"msys64/ucrt64/bin/g++.exe",L"msys64/mingw64/bin/g++.exe",L"mingw64/bin/g++.exe",L"MinGW/bin/g++.exe",L"winlibs/mingw64/bin/g++.exe"}) {
            auto p=fs::path(base)/rel; if(fileExists(p)) return p;
        }
    }
    return {};
}
fs::path locatePython(const fs::path& source,const fs::path& workspace,const fs::path& preference) {
    if (!preference.empty() && preference!=L"auto" && preference!=L"python.exe") return explicitPath(preference,L"python.exe");
    auto local=[](const fs::path& dir)->fs::path {
        if(dir.empty()) return {};
        for(auto name:{L".venv",L"venv",L"env"}) { auto p=dir/name/L"Scripts/python.exe"; if(fileExists(p)) return p; }
        return {};
    };
    for(auto dir=source.parent_path();!dir.empty();) {
        if(auto p=local(dir);!p.empty()) return p;
        auto parent=dir.parent_path(); if(parent==dir) break; dir=parent;
    }
    if(auto p=local(workspace);!p.empty()) return p;
    if(auto p=envPath(L"VIRTUAL_ENV",L"Scripts/python.exe");fileExists(p)) return p;
    if(auto p=envPath(L"CONDA_PREFIX",L"python.exe");fileExists(p)) return p;
    if(auto p=fromPath(L"python.exe");!p.empty()) return p;
    for(auto base:{envPath(L"LOCALAPPDATA",L"Programs/Python"),fs::path(env(L"ProgramFiles")),fs::path(env(L"ProgramFiles(x86)"))}) {
        // Only look inside Python installation directories, not unrelated apps.
        std::error_code ec;
        if(base.empty()) continue;
        std::vector<fs::path> choices;
        for(fs::directory_iterator it(base,fs::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)) {
            auto name=it->path().filename().wstring();
            if(name.rfind(L"Python",0)==0 && fileExists(it->path()/L"python.exe")) choices.push_back(it->path()/L"python.exe");
        }
        std::sort(choices.rbegin(),choices.rend()); if(!choices.empty()) return choices.front();
    }
    if(auto p=envPath(L"USERPROFILE",L"scoop/apps/python/current/python.exe");fileExists(p)) return p;
    if(auto p=fromPath(L"py.exe");!p.empty()) return p;
    if(auto p=envPath(L"LOCALAPPDATA",L"Programs/Python/Launcher/py.exe");fileExists(p)) return p;
    return {};
}

BuildResult buildFile(const fs::path& source,const fs::path& workspace,const fs::path& compiler,const fs::path& python,bool run,const std::shared_ptr<RunSession>& session) {
    BuildResult result;
    try {
        auto dir=source.parent_path()/".miniide";
        fs::create_directories(dir);
        auto log=dir/"output.log";
        if(isPython(source)) {
            auto py=locatePython(source,workspace,python);
            if(py.empty()) { result.log="Python not found. Install Python 3 or select python.exe in Settings.\n"; return result; }
            result.log="Python: "+py.u8string()+"\nChecking "+source.filename().u8string()+"\n\n";
            std::vector<std::wstring> args;
            if(py.filename()==L"py.exe") args.push_back(L"-3");
            auto check=args; check.insert(check.end(),{L"-X",L"utf8",L"-m",L"py_compile",source.wstring()});
            int code=process(py,check,source.parent_path(),log,60000,result.log,session);
            if(code) { result.log+="\nPython check failed (exit "+std::to_string(code)+").\n"; return result; }
            result.log+="Syntax check passed.\n"; result.ok=true;
            if(run && !session->stop) {
                args.insert(args.end(),{L"-X",L"utf8",L"-u",source.wstring()});
                result.log+="\n--- Program output ---\n";
                code=process(py,args,source.parent_path(),log,0,result.log,session,true);
                result.log+="\nProcess exited with code "+std::to_string(code)+".\n"; result.ok=code==0;
            }
            return result;
        }
        const auto gcc=locateGcc(compiler);
        if(gcc.empty()) { result.log="G++ not found. Install MinGW-w64 (MSYS2 UCRT64) or choose g++.exe in Settings.\n"; return result; }
        auto exe=dir/(source.stem().wstring()+L".exe");
        result.log="Compiler: "+gcc.u8string()+"\nBuilding "+source.filename().u8string()+" (C++17)\n\n";
        int code=process(gcc,{source.wstring(),L"-std=c++17",L"-Wall",L"-Wextra",L"-static-libgcc",L"-static-libstdc++",L"-o",exe.wstring()},source.parent_path(),log,60000,result.log,session);
        if(code) { result.log+="\nBuild failed (exit "+std::to_string(code)+").\n"; return result; }
        result.log+="\nBuild succeeded.\n"; result.ok=true;
        if(run && !session->stop) {
            result.log+="\n--- Program output ---\n";
            code=process(exe,{},source.parent_path(),log,0,result.log,session,true,gcc.parent_path());
            result.log+="\nProcess exited with code "+std::to_string(code)+".\n"; result.ok=code==0;
        }
    } catch(const std::exception& e) { result.log+=std::string("Error: ")+e.what()+'\n'; result.ok=false; }
    return result;
}
