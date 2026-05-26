#include "crash_diagnostics.h"
#include "logger.h"

#include <ShlObj.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>

#pragma comment(lib, "Shell32.lib")

namespace {
HMODULE g_module = nullptr;
PVOID g_vectoredHandler = nullptr;
std::string g_statePath;
std::string g_crashPath;
std::mutex g_fileMutex;
std::atomic<unsigned long long> g_heartbeat{0};
std::atomic<unsigned long long> g_jniExceptions{0};
std::atomic<unsigned long long> g_nativeExceptions{0};
std::atomic<DWORD> g_lastThread{0};
std::atomic<DWORD> g_lastExceptionCode{0};
std::atomic<void*> g_lastExceptionAddress{nullptr};
std::atomic<bool> g_jniStormLogged{false};

thread_local const char* t_phase = "none";
thread_local const char* t_module = "none";

std::string Timestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &time);
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return out.str();
}

std::string MeshDir() {
    char appdata[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) {
        std::string dir = std::string(appdata) + "\\MeshClient";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir;
    }
    return ".";
}

std::string PointerString(const void* value) {
    std::ostringstream out;
    out << "0x" << std::hex << std::uppercase << reinterpret_cast<uintptr_t>(value);
    return out.str();
}

bool AddressBelongsToMesh(void* address) {
    if (!address || !g_module)
        return false;

    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(address, &info, sizeof(info)))
        return false;
    return info.AllocationBase == g_module;
}

void AppendCrashLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_fileMutex);
    std::ofstream file(g_crashPath, std::ios::app);
    if (file.is_open())
        file << "[" << Timestamp() << "] " << line << "\n";
}

void WriteState(const char* reason) {
    std::lock_guard<std::mutex> lock(g_fileMutex);
    std::ofstream file(g_statePath, std::ios::trunc);
    if (!file.is_open())
        return;

    file << "{\n";
    file << "  \"time\": \"" << Timestamp() << "\",\n";
    file << "  \"reason\": \"" << (reason ? reason : "heartbeat") << "\",\n";
    file << "  \"threadId\": " << GetCurrentThreadId() << ",\n";
    file << "  \"phase\": \"" << (t_phase ? t_phase : "none") << "\",\n";
    file << "  \"module\": \"" << (t_module ? t_module : "none") << "\",\n";
    file << "  \"heartbeat\": " << g_heartbeat.load() << ",\n";
    file << "  \"jniExceptions\": " << g_jniExceptions.load() << ",\n";
    file << "  \"nativeExceptions\": " << g_nativeExceptions.load() << ",\n";
    file << "  \"lastThread\": " << g_lastThread.load() << ",\n";
    file << "  \"lastExceptionCode\": " << g_lastExceptionCode.load() << ",\n";
    file << "  \"lastExceptionAddress\": \"" << PointerString(g_lastExceptionAddress.load()) << "\"\n";
    file << "}\n";
}

LONG CALLBACK VectoredExceptionHandler(PEXCEPTION_POINTERS info) {
    if (!info || !info->ExceptionRecord)
        return EXCEPTION_CONTINUE_SEARCH;

    DWORD code = info->ExceptionRecord->ExceptionCode;
    void* address = info->ExceptionRecord->ExceptionAddress;
    bool meshOwned = AddressBelongsToMesh(address);
    bool severe = code == EXCEPTION_ACCESS_VIOLATION ||
                  code == EXCEPTION_ILLEGAL_INSTRUCTION ||
                  code == EXCEPTION_STACK_OVERFLOW ||
                  code == EXCEPTION_ARRAY_BOUNDS_EXCEEDED ||
                  code == EXCEPTION_INT_DIVIDE_BY_ZERO;

    if (meshOwned && severe) {
        g_nativeExceptions.fetch_add(1);
        g_lastThread.store(GetCurrentThreadId());
        g_lastExceptionCode.store(code);
        g_lastExceptionAddress.store(address);

        std::ostringstream out;
        out << "Native exception in Mesh.dll"
            << " code=0x" << std::hex << std::uppercase << code
            << " address=" << PointerString(address)
            << " phase=" << (t_phase ? t_phase : "none")
            << " module=" << (t_module ? t_module : "none");
        AppendCrashLine(out.str());
        WriteState("native-exception");
    }

    return EXCEPTION_CONTINUE_SEARCH;
}
}

CrashDiagnostics::ScopedPhase::ScopedPhase(const char* phase) : m_previous(t_phase) {
    CrashDiagnostics::SetPhase(phase);
}

CrashDiagnostics::ScopedPhase::~ScopedPhase() {
    t_phase = m_previous;
}

CrashDiagnostics::ScopedModule::ScopedModule(const char* module) : m_previous(t_module) {
    CrashDiagnostics::SetModule(module);
}

CrashDiagnostics::ScopedModule::~ScopedModule() {
    t_module = m_previous;
}

void CrashDiagnostics::Init(HMODULE module) {
    g_module = module;
    std::string dir = MeshDir();
    g_statePath = dir + "\\CrashState.json";
    g_crashPath = dir + "\\CrashDiagnostics.log";

    {
        std::lock_guard<std::mutex> lock(g_fileMutex);
        std::ofstream file(g_crashPath, std::ios::app);
        if (file.is_open())
            file << "\n[" << Timestamp() << "] === Mesh crash diagnostics initialized ===\n";
    }

    if (!g_vectoredHandler)
        g_vectoredHandler = AddVectoredExceptionHandler(1, VectoredExceptionHandler);

    WriteState("init");
    Logger::Info("Crash diagnostics initialized");
}

void CrashDiagnostics::Shutdown() {
    WriteState("shutdown");
    if (g_vectoredHandler) {
        RemoveVectoredExceptionHandler(g_vectoredHandler);
        g_vectoredHandler = nullptr;
    }
    AppendCrashLine("=== Mesh crash diagnostics shutdown ===");
}

void CrashDiagnostics::Heartbeat() {
    unsigned long long value = g_heartbeat.fetch_add(1) + 1;
    if (value % 120 == 0)
        WriteState("heartbeat");
}

void CrashDiagnostics::SetPhase(const char* phase) {
    t_phase = phase && phase[0] ? phase : "none";
}

void CrashDiagnostics::SetModule(const char* module) {
    t_module = module && module[0] ? module : "none";
}

void CrashDiagnostics::RecordJniException(const char* where) {
    unsigned long long count = g_jniExceptions.fetch_add(1) + 1;
    if (count <= 8 || (count % 100) == 0) {
        std::ostringstream out;
        out << "JNI exception cleared at " << (where ? where : "unknown")
            << " count=" << count
            << " phase=" << (t_phase ? t_phase : "none")
            << " module=" << (t_module ? t_module : "none");
        AppendCrashLine(out.str());
    }

    if (count >= 50 && !g_jniStormLogged.exchange(true)) {
        Logger::Warn("Crash diagnostics: JNI exception storm detected; check CrashDiagnostics.log");
        WriteState("jni-exception-storm");
    }
}

void CrashDiagnostics::RecordMessage(const char* message) {
    AppendCrashLine(message ? message : "message");
}
