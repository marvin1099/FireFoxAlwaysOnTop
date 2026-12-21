#include "aot/install.hpp"

#include "aot/result.hpp"

#include <cstdlib>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <filesystem>
#endif

namespace aot {
namespace {

std::string pathToUtf8(const std::filesystem::path& path)
{
    const auto value = path.u8string();
    return std::string(
        reinterpret_cast<const char*>(value.data()),
        value.size()
    );
}

bool writeManifest(
    const std::filesystem::path& manifestPath,
    const std::filesystem::path& executablePath,
    std::string& error
)
{
    std::error_code filesystemError;
    std::filesystem::create_directories(manifestPath.parent_path(), filesystemError);
    if (filesystemError) {
        error = "Could not create " + pathToUtf8(manifestPath.parent_path())
            + ": " + filesystemError.message();
        return false;
    }

    std::ofstream manifest(manifestPath, std::ios::binary | std::ios::trunc);
    if (!manifest) {
        error = "Could not write " + pathToUtf8(manifestPath);
        return false;
    }

    manifest << "{\n"
             << "  \"name\": \"always_on_top\",\n"
             << "  \"description\": \"Always on Top\",\n"
             << "  \"path\": \"" << jsonEscape(pathToUtf8(executablePath)) << "\",\n"
             << "  \"type\": \"stdio\",\n"
             << "  \"allowed_extensions\": "
                "[\"{E6C93316-271E-4b3d-8D7E-FE11B4350AEB}\"]\n"
             << "}\n";
    manifest.close();
    if (!manifest) {
        error = "Could not finish writing " + pathToUtf8(manifestPath);
        return false;
    }

#ifndef _WIN32
    std::filesystem::permissions(
        manifestPath,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace,
        filesystemError
    );
    if (filesystemError) {
        error = "Could not set permissions on " + pathToUtf8(manifestPath)
            + ": " + filesystemError.message();
        return false;
    }
#endif
    return true;
}

} // namespace

bool installFirefoxHost(
    const std::filesystem::path& executablePath,
    std::string& error
)
{
#ifdef _WIN32
    const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
    if (localAppData == nullptr || localAppData[0] == L'\0') {
        error = "LOCALAPPDATA is not set";
        return false;
    }
    const std::filesystem::path manifestPath =
        std::filesystem::path(localAppData)
        / L"Mozilla" / L"NativeMessagingHosts" / L"always_on_top.json";

    if (!writeManifest(manifestPath, executablePath, error)) {
        return false;
    }

    HKEY key = nullptr;
    constexpr wchar_t registryPath[] =
        L"Software\\Mozilla\\NativeMessagingHosts\\always_on_top";
    const auto createStatus = RegCreateKeyExW(
        HKEY_CURRENT_USER,
        registryPath,
        0,
        nullptr,
        REG_OPTION_NON_VOLATILE,
        KEY_SET_VALUE,
        nullptr,
        &key,
        nullptr
    );
    if (createStatus != ERROR_SUCCESS) {
        error = "Could not create the Firefox native host registry key (error "
            + std::to_string(createStatus) + ")";
        return false;
    }

    const auto manifestString = manifestPath.native();
    const auto valueBytes = static_cast<DWORD>(
        (manifestString.size() + 1) * sizeof(wchar_t)
    );
    const auto setStatus = RegSetValueExW(
        key,
        nullptr,
        0,
        REG_SZ,
        reinterpret_cast<const BYTE*>(manifestString.c_str()),
        valueBytes
    );
    RegCloseKey(key);
    if (setStatus != ERROR_SUCCESS) {
        error = "Could not register the Firefox native host (error "
            + std::to_string(setStatus) + ")";
        return false;
    }
#else
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        error = "HOME is not set";
        return false;
    }
    const std::filesystem::path manifestPath =
        std::filesystem::path(home)
        / ".mozilla" / "native-messaging-hosts" / "always_on_top.json";
    if (!writeManifest(manifestPath, executablePath, error)) {
        return false;
    }
#endif
    return true;
}

} // namespace aot
