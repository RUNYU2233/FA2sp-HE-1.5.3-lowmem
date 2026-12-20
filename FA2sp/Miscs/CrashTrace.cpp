// NOTE: the MFC-bearing header must come first. MFC rejects <windows.h>
// included before <afx*.h>, so let FA2PP.h (via Logger.h) pull in Win32 headers.
#include "../Logger.h"
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>
#include <vector>

// Diagnostic helper: when an unhandled C++ exception escapes to the top level
// (E06D7363), the existing filter only records registers and a raw stack dump,
// which is not enough to tell *which* module threw. This filter runs first,
// resolves the stack against the loaded module list and writes one line per
// candidate return address (module+offset), then chains to the previous filter
// so the usual crash backup still happens.
namespace CrashTrace
{
    struct ModuleRange
    {
        DWORD base = 0;
        DWORD size = 0;
        char  name[64] = {};
    };

    static std::vector<ModuleRange> g_modules;
    static bool g_installed = false;
    static bool g_active = false;
    static LPTOP_LEVEL_EXCEPTION_FILTER g_previous = nullptr;

    static void LoadModules()
    {
        if (!g_modules.empty())
            return;

        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                               GetCurrentProcessId());
        if (snap == INVALID_HANDLE_VALUE)
            return;

        MODULEENTRY32 me{};
        me.dwSize = sizeof(me);
        if (Module32First(snap, &me))
        {
            do
            {
                ModuleRange r;
                r.base = static_cast<DWORD>(reinterpret_cast<DWORD_PTR>(me.modBaseAddr));
                r.size = static_cast<DWORD>(me.modBaseSize);
                strncpy_s(r.name, sizeof(r.name), me.szModule, _TRUNCATE);
                g_modules.push_back(r);
            } while (Module32Next(snap, &me));
        }
        CloseHandle(snap);
    }

    static const ModuleRange* Find(DWORD addr)
    {
        for (const auto& m : g_modules)
        {
            if (addr >= m.base && addr < m.base + m.size)
                return &m;
        }
        return nullptr;
    }

    static void LogAddress(int index, DWORD addr)
    {
        const ModuleRange* m = Find(addr);
        if (!m)
            return;
        // Skip image headers and data-only ranges that cannot be code.
        DWORD off = addr - m->base;
        if (off < 0x1000)
            return;
        Logger::Raw("[Trace] #%02d %s+0x%X\n", index, m->name, off);
    }

    static LONG WINAPI Filter(EXCEPTION_POINTERS* ep)
    {
        if (g_active)
            return g_previous ? g_previous(ep) : EXCEPTION_CONTINUE_SEARCH;
        g_active = true;

        LoadModules();

        if (ep && ep->ExceptionRecord)
        {
            const EXCEPTION_RECORD* er = ep->ExceptionRecord;
            Logger::Raw("[Trace] exception 0x%08X at 0x%08X, %u module(s) known\n",
                        static_cast<unsigned>(er->ExceptionCode),
                        static_cast<unsigned>(reinterpret_cast<DWORD_PTR>(er->ExceptionAddress)),
                        static_cast<unsigned>(g_modules.size()));
            LogAddress(0, static_cast<DWORD>(reinterpret_cast<DWORD_PTR>(er->ExceptionAddress)));

            if (er->ExceptionCode == 0xE06D7363 && er->NumberParameters >= 4)
            {
                // ExceptionInformation[3] is the _ThrowInfo*; its first field is
                // the exception type name for MSVC C++ exceptions.
                DWORD typeName = 0;
                __try
                {
                    const DWORD throwInfo = static_cast<DWORD>(er->ExceptionInformation[3]);
                    const DWORD pCatchable = *reinterpret_cast<const DWORD*>(throwInfo + 0x0C);
                    const DWORD pType = *reinterpret_cast<const DWORD*>(pCatchable);
                    const DWORD namePtr = *reinterpret_cast<const DWORD*>(pType);
                    if (namePtr > 0x10000)
                        typeName = namePtr;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    typeName = 0;
                }
                if (typeName)
                    Logger::Raw("[Trace] thrown type: %s\n", reinterpret_cast<const char*>(typeName));
            }
        }

        if (ep && ep->ContextRecord)
        {
            const CONTEXT* ctx = ep->ContextRecord;
            const DWORD esp = static_cast<DWORD>(ctx->Esp);
            int index = 1;
            for (DWORD off = 0; off < 0x1000 && index < 48; off += 4)
            {
                DWORD value = 0;
                memcpy(&value, reinterpret_cast<const void*>(esp + off), sizeof(value));
                if (value >= 0x10000 && Find(value))
                    LogAddress(index++, value);
            }
        }

        Logger::Raw("[Trace] end of trace\n");

        g_active = false;
        return g_previous ? g_previous(ep) : EXCEPTION_CONTINUE_SEARCH;
    }

    static void Install()
    {
        if (g_installed)
            return;
        g_previous = ::SetUnhandledExceptionFilter(Filter);
        g_installed = true;
    }
}

// Kept as a separate translation unit so the installer can be called from the
// loading hooks without pulling windows headers into them.
void CrashTraceInstall()
{
    CrashTrace::Install();
}
