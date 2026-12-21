#include "aot/install.hpp"
#include "aot/native_messaging.hpp"
#include "aot/platform.hpp"
#include "aot/result.hpp"

#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

bool standardInputIsTerminal()
{
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

std::filesystem::path resolveExecutablePath(const char* argumentZero)
{
#ifdef _WIN32
    (void)argumentZero;
    std::wstring modulePath(32768, L'\0');
    const DWORD length = GetModuleFileNameW(
        nullptr,
        modulePath.data(),
        static_cast<DWORD>(modulePath.size())
    );
    if (length == 0 || length >= modulePath.size()) {
        return {};
    }
    modulePath.resize(length);
    std::error_code error;
    return std::filesystem::canonical(std::filesystem::path(modulePath), error);
#else
    const std::filesystem::path requested(argumentZero);
    std::error_code error;
    if (std::filesystem::exists(requested, error) && !error) {
        return std::filesystem::canonical(requested, error);
    }

    if (requested.has_parent_path()) {
        return {};
    }

    const char* pathEnvironment = std::getenv("PATH");
    if (pathEnvironment == nullptr) {
        return {};
    }

#ifdef _WIN32
    constexpr char separator = ';';
#else
    constexpr char separator = ':';
#endif
    const std::string pathList(pathEnvironment);
    std::size_t begin = 0;
    while (begin <= pathList.size()) {
        const auto end = pathList.find(separator, begin);
        const auto directory = pathList.substr(
            begin,
            end == std::string::npos ? std::string::npos : end - begin
        );
        const auto candidate =
            (directory.empty() ? std::filesystem::path(".")
                               : std::filesystem::path(directory))
            / requested;
        error.clear();
        if (std::filesystem::exists(candidate, error) && !error) {
            return std::filesystem::canonical(candidate, error);
        }
        if (end == std::string::npos) {
            break;
        }
        begin = end + 1;
    }
    return {};
#endif
}

void printUsage(std::ostream& output)
{
    output << "Firefox Always on Top native messaging host\n"
              "\n"
              "Usage:\n"
              "  always_on_top --install  Register the host with Firefox\n"
              "  always_on_top --install --with-binary\n"
              "                           Copy to the standard user location, then register\n"
              "  always_on_top --install --binary-dir DIRECTORY\n"
              "                           Copy to a custom location, then register\n"
              "  always_on_top --install --manifest-dir DIRECTORY\n"
              "                           Use a custom browser manifest directory\n"
              "  always_on_top --help     Show this help\n"
              "  always_on_top            Toggle the window under the pointer\n"
              "\n"
              "When launched by Firefox, the program reads and writes native "
              "messaging frames on stdin/stdout.\n";
}

int reportToTerminal(const aot::ToggleResult& result)
{
    if (result.status == aot::ResultStatus::Ok) {
        std::cout << (result.enabled ? "Enabled" : "Disabled")
                  << " always on top";
        if (!result.title.empty()) {
            std::cout << " for \"" << result.title << '"';
        }
        std::cout << ".\n";
        return 0;
    }

    std::cerr << result.message << '\n';
    return result.status == aot::ResultStatus::Unsupported ? 2 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "--help") {
        printUsage(std::cout);
        return 0;
    }

    if (argc >= 2 && std::string(argv[1]) == "--install") {
        aot::InstallOptions options;
        bool manifestDirectorySpecified = false;
        bool binaryDirectorySpecified = false;
        int argumentIndex = 2;
        while (argumentIndex < argc) {
            const std::string argument(argv[argumentIndex]);
            if (argument == "--with-binary" && !options.installBinary) {
                options.installBinary = true;
                ++argumentIndex;
            } else if (argument == "--manifest-dir"
                       && !manifestDirectorySpecified
                       && argumentIndex + 1 < argc
                       && argv[argumentIndex + 1][0] != '\0') {
                options.manifestDirectory =
                    std::filesystem::u8path(argv[argumentIndex + 1]);
                manifestDirectorySpecified = true;
                argumentIndex += 2;
            } else if (argument == "--binary-dir"
                       && !binaryDirectorySpecified
                       && argumentIndex + 1 < argc
                       && argv[argumentIndex + 1][0] != '\0') {
                options.binaryDirectory =
                    std::filesystem::u8path(argv[argumentIndex + 1]);
                binaryDirectorySpecified = true;
                argumentIndex += 2;
            } else {
                printUsage(std::cerr);
                return 2;
            }
        }

        const auto executablePath = resolveExecutablePath(argv[0]);
        if (executablePath.empty()) {
            std::cerr << "Could not resolve the executable path.\n";
            return 1;
        }

        std::string error;
        if (!aot::installFirefoxHost(executablePath, error, options)) {
            std::cerr << "Firefox host installation failed: " << error << '\n';
            return 1;
        }
        std::cout << "Firefox native messaging host registered.\n";
        return 0;
    }

    if (standardInputIsTerminal()) {
        if (argc != 1) {
            printUsage(std::cerr);
            return 2;
        }
        return reportToTerminal(aot::toggleWindowOnTop());
    }

    // Firefox passes the manifest path and extension ID as arguments when it
    // launches a native messaging host. The request itself is carried on
    // stdin, so those browser-supplied arguments do not affect host behavior.
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    for (;;) {
        std::string request;
        std::string error;
        const auto readStatus =
            aot::readNativeMessage(std::cin, request, error);
        if (readStatus == aot::MessageReadStatus::EndOfStream) {
            return 0;
        }
        if (readStatus == aot::MessageReadStatus::Error) {
            std::cerr << error << '\n';
            return 1;
        }

        (void)request;
        const auto result = aot::toggleWindowOnTop();
        if (result.status == aot::ResultStatus::Ok) {
            // This extension treats Firefox's native-host disconnect as the
            // success signal and uses it to update its toolbar icon.
            return 0;
        }

        const auto response = aot::toJson(result);
        if (!aot::writeNativeMessage(std::cout, response, error)) {
            std::cerr << error << '\n';
            return 1;
        }
    }
}
