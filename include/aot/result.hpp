#pragma once

#include <string>

namespace aot {

enum class ResultStatus {
    Ok,
    Unsupported,
    Error,
};

struct ToggleResult {
    ResultStatus status{ResultStatus::Error};
    bool enabled{false};
    std::string title;
    std::string message;
};

ToggleResult success(bool enabled, std::string title);
ToggleResult unsupported(std::string message);
ToggleResult failure(std::string message);
std::string toJson(const ToggleResult& result);
std::string statusName(ResultStatus status);
std::string jsonEscape(const std::string& value);

} // namespace aot
