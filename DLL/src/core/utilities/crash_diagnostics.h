#pragma once

#include <Windows.h>

class CrashDiagnostics {
public:
    class ScopedPhase {
    public:
        explicit ScopedPhase(const char* phase);
        ~ScopedPhase();
    private:
        const char* m_previous;
    };

    class ScopedModule {
    public:
        explicit ScopedModule(const char* module);
        ~ScopedModule();
    private:
        const char* m_previous;
    };

    static void Init(HMODULE module);
    static void Shutdown();
    static void Heartbeat();
    static void SetPhase(const char* phase);
    static void SetModule(const char* module);
    static void RecordJniException(const char* where);
    static void RecordMessage(const char* message);
};
