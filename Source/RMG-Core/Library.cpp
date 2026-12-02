/*
 * Rosalie's Mupen GUI - https://github.com/Rosalie241/RMG
 *  Copyright (C) 2020-2026 Rosalie Wanders <rosalie@mailbox.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 3.
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#include "Library.hpp"

#ifdef RMG_WIIU
#include "WiiU/rmgcore/wiiu_registry.h"
#include <string>
#elif !defined(_WIN32)
#include <dlfcn.h>
#endif

#ifdef RMG_WIIU
// Wii U has no dlopen: a library is a table registered under its file name
// (see Source/WiiU/rmgcore/wiiu_registry.h), the handle is the table pointer.
static std::string l_WiiULibraryError;

static std::string wiiu_base_name(const std::filesystem::path& path)
{
    return path.filename().string();
}
#endif

//
// Exported Functions
//

CORE_EXPORT CoreLibraryHandle CoreOpenLibrary(std::filesystem::path path)
{
#ifdef RMG_WIIU
    const std::string name = wiiu_base_name(path);
    const wiiu_symbol* table = wiiu_find_library(name.c_str());
    if (table == nullptr)
    {
        l_WiiULibraryError = "library \"" + name + "\" is not registered";
        return nullptr;
    }
    l_WiiULibraryError.clear();
    return const_cast<wiiu_symbol*>(table);
#elif defined(_WIN32)
    return LoadLibraryW(path.wstring().c_str());
#else // Linux
    return dlopen(path.string().c_str(), RTLD_LAZY);
#endif
}

CORE_EXPORT CoreLibrarySymbol CoreGetLibrarySymbol(CoreLibraryHandle handle, const char* symbol)
{
#ifdef RMG_WIIU
    return reinterpret_cast<CoreLibrarySymbol>(
        wiiu_library_symbol(static_cast<const wiiu_symbol*>(handle), symbol));
#elif defined(_WIN32)
    return GetProcAddress(handle, symbol);
#else
    return dlsym(handle, symbol);
#endif // Linux
}

CORE_EXPORT void CoreCloseLibrary(CoreLibraryHandle handle)
{
#ifdef RMG_WIIU
    (void)handle; // registered tables stay alive for the whole process
#elif defined(_WIN32)
    FreeLibrary(handle);
#else
    dlclose(handle);
#endif // Linux
}

CORE_EXPORT std::string CoreGetLibraryError(void)
{
#ifdef RMG_WIIU
    return l_WiiULibraryError;
#elif defined(_WIN32)
    DWORD err = GetLastError();
    LPSTR buf = nullptr;

    size_t size =
        FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, err, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), (LPSTR)&buf, 0, nullptr);

    std::string msg(buf, size);

    LocalFree(buf);

    return msg;
#else // Linux
    return std::string(dlerror());
#endif
}

bool CoreLibraryExists(std::filesystem::path path)
{
#ifdef RMG_WIIU
    const std::string name = wiiu_base_name(path);
    return wiiu_find_library(name.c_str()) != nullptr;
#else
    return std::filesystem::is_regular_file(path);
#endif
}
