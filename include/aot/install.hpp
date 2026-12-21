#pragma once

#include <filesystem>
#include <string>

namespace aot {

bool installFirefoxHost(
    const std::filesystem::path& executablePath,
    std::string& error
);

} // namespace aot
