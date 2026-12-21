#pragma once

#include <filesystem>
#include <string>

namespace aot {

struct InstallOptions {
    std::filesystem::path manifestDirectory;
    bool installBinary = false;
    std::filesystem::path binaryDirectory;
};

bool installFirefoxHost(
    const std::filesystem::path& executablePath,
    std::string& error,
    const InstallOptions& options = {}
);

} // namespace aot
