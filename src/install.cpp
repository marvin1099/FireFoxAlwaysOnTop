#include "aot/install.hpp"

#include "aot/result.hpp"

#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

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

bool resolveManifestDirectory(
    const std::filesystem::path& requestedDirectory,
    std::filesystem::path& resolvedDirectory,
    std::string& error
)
{
    std::error_code filesystemError;
    resolvedDirectory =
        std::filesystem::absolute(requestedDirectory, filesystemError);
    if (filesystemError) {
        error = "Could not resolve manifest directory "
            + pathToUtf8(requestedDirectory) + ": "
            + filesystemError.message();
        return false;
    }
    return true;
}

bool defaultBinaryDirectory(
    std::filesystem::path& directory,
    std::string& error
)
{
#ifdef _WIN32
    const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
    if (localAppData == nullptr || localAppData[0] == L'\0') {
        error = "LOCALAPPDATA is not set";
        return false;
    }
    directory = std::filesystem::path(localAppData)
        / L"Programs" / L"FirefoxAlwaysOnTop";
#else
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        error = "HOME is not set";
        return false;
    }
    directory = std::filesystem::path(home) / ".local" / "bin";
#endif
    return true;
}

std::filesystem::path installedBinaryFileName()
{
#ifdef _WIN32
    return L"always_on_top.exe";
#else
    return "always_on_top";
#endif
}

bool copyExecutable(
    const std::filesystem::path& sourcePath,
    const std::filesystem::path& requestedDirectory,
    std::filesystem::path& installedPath,
    std::string& error
)
{
    std::filesystem::path directory;
    if (!resolveManifestDirectory(requestedDirectory, directory, error)) {
        return false;
    }

    std::error_code filesystemError;
    std::filesystem::create_directories(directory, filesystemError);
    if (filesystemError) {
        error = "Could not create binary directory " + pathToUtf8(directory)
            + ": " + filesystemError.message();
        return false;
    }

    installedPath = directory / installedBinaryFileName();
    filesystemError.clear();
    if (std::filesystem::exists(installedPath, filesystemError)
        && !filesystemError) {
        const bool sameFile =
            std::filesystem::equivalent(sourcePath, installedPath, filesystemError);
        if (!filesystemError && sameFile) {
            return true;
        }
    }

    filesystemError.clear();
    if (!std::filesystem::copy_file(
            sourcePath,
            installedPath,
            std::filesystem::copy_options::overwrite_existing,
            filesystemError
        )) {
        error = "Could not install executable to " + pathToUtf8(installedPath)
            + ": " + filesystemError.message();
        return false;
    }
    return true;
}

} // namespace

bool installFirefoxHost(
    const std::filesystem::path& executablePath,
    std::string& error,
    const InstallOptions& options
)
{
    error.clear();
    std::filesystem::path hostExecutablePath = executablePath;
    if (options.installBinary || !options.binaryDirectory.empty()) {
        std::filesystem::path binaryDirectory = options.binaryDirectory;
        if (binaryDirectory.empty()
            && !defaultBinaryDirectory(binaryDirectory, error)) {
            return false;
        }
        if (!copyExecutable(
                executablePath,
                binaryDirectory,
                hostExecutablePath,
                error
            )) {
            return false;
        }
    }

#ifdef _WIN32
    std::filesystem::path resolvedDirectory;
    if (options.manifestDirectory.empty()) {
        const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
        if (localAppData == nullptr || localAppData[0] == L'\0') {
            error = "LOCALAPPDATA is not set";
            return false;
        }
        resolvedDirectory =
            std::filesystem::path(localAppData)
            / L"Mozilla" / L"NativeMessagingHosts";
    } else if (!resolveManifestDirectory(
                   options.manifestDirectory,
                   resolvedDirectory,
                   error
               )) {
        return false;
    }
    const std::filesystem::path manifestPath =
        resolvedDirectory / L"always_on_top.json";

    if (!writeManifest(manifestPath, hostExecutablePath, error)) {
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

    if (!options.manifestDirectory.empty()) {
        std::filesystem::path resolvedDirectory;
        if (!resolveManifestDirectory(
                options.manifestDirectory,
                resolvedDirectory,
                error
            )) {
            return false;
        }
        return writeManifest(
            resolvedDirectory / "always_on_top.json",
            hostExecutablePath,
            error
        );
    }

    const std::filesystem::path homeDirectory(home);
    std::filesystem::path xdgConfigHome = homeDirectory / ".config";
    const char* xdgConfigValue = std::getenv("XDG_CONFIG_HOME");
    if (xdgConfigValue != nullptr && xdgConfigValue[0] != '\0') {
        const std::filesystem::path requestedXdgConfig(xdgConfigValue);
        if (requestedXdgConfig.is_absolute()) {
            xdgConfigHome = requestedXdgConfig;
        }
    }

    const std::vector<std::filesystem::path> manifestPaths{
        xdgConfigHome / "mozilla" / "native-messaging-hosts"
            / "always_on_top.json",
        homeDirectory / ".mozilla" / "native-messaging-hosts"
            / "always_on_top.json",
    };
    for (std::size_t index = 0; index < manifestPaths.size(); ++index) {
        if (index != 0
            && manifestPaths[index].lexically_normal()
                == manifestPaths[0].lexically_normal()) {
            continue;
        }
        if (!writeManifest(manifestPaths[index], hostExecutablePath, error)) {
            return false;
        }
    }
#endif
    return true;
}

} // namespace aot
