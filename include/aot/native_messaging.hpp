#pragma once

#include <iosfwd>
#include <string>

namespace aot {

enum class MessageReadStatus {
    Message,
    EndOfStream,
    Error,
};

constexpr unsigned int kMaximumNativeMessageBytes = 1024U * 1024U;

MessageReadStatus readNativeMessage(
    std::istream& input,
    std::string& message,
    std::string& error
);

bool writeNativeMessage(
    std::ostream& output,
    const std::string& message,
    std::string& error
);

} // namespace aot
