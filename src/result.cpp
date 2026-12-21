#include "aot/result.hpp"

#include <sstream>
#include <utility>

namespace aot {

ToggleResult success(bool enabled, std::string title)
{
    return {ResultStatus::Ok, enabled, std::move(title), {}};
}

ToggleResult unsupported(std::string message)
{
    return {ResultStatus::Unsupported, false, {}, std::move(message)};
}

ToggleResult failure(std::string message)
{
    return {ResultStatus::Error, false, {}, std::move(message)};
}

std::string statusName(ResultStatus status)
{
    switch (status) {
    case ResultStatus::Ok:
        return "ok";
    case ResultStatus::Unsupported:
        return "unsupported";
    case ResultStatus::Error:
        return "error";
    }
    return "error";
}

std::string jsonEscape(const std::string& value)
{
    std::ostringstream escaped;
    for (const unsigned char character : value) {
        switch (character) {
        case '"':
            escaped << "\\\"";
            break;
        case '\\':
            escaped << "\\\\";
            break;
        case '\b':
            escaped << "\\b";
            break;
        case '\f':
            escaped << "\\f";
            break;
        case '\n':
            escaped << "\\n";
            break;
        case '\r':
            escaped << "\\r";
            break;
        case '\t':
            escaped << "\\t";
            break;
        default:
            if (character < 0x20) {
                constexpr char digits[] = "0123456789abcdef";
                escaped << "\\u00" << digits[(character >> 4) & 0x0f]
                        << digits[character & 0x0f];
            } else {
                escaped << static_cast<char>(character);
            }
        }
    }
    return escaped.str();
}

std::string toJson(const ToggleResult& result)
{
    std::ostringstream json;
    json << "{\"status\":\"" << statusName(result.status) << '"';

    if (result.status == ResultStatus::Ok) {
        json << ",\"enabled\":" << (result.enabled ? "true" : "false")
             << ",\"title\":\"" << jsonEscape(result.title) << '"';
    } else {
        json << ",\"message\":\"" << jsonEscape(result.message) << '"';
    }

    json << '}';
    return json.str();
}

} // namespace aot
