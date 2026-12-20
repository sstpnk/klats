#include <windows.h>
#include <delayimp.h>

namespace {

FARPROC WINAPI systemDll(unsigned notification, PDelayLoadInfo info) {
    if (notification != dliNotePreLoadLibrary) return nullptr;
    // Delayed dependencies are Windows components. Never search the portable EXE's directory
    // or the working directory for a DLL with the same name.
    HMODULE module = LoadLibraryExA(info->szDll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) RaiseException(ERROR_MOD_NOT_FOUND, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    return reinterpret_cast<FARPROC>(module);
}

}  // namespace

extern "C" const PfnDliHook __pfnDliNotifyHook2 = systemDll;
