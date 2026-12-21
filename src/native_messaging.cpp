#include "aot/native_messaging.hpp"

#include <array>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>

namespace aot {

MessageReadStatus readNativeMessage(
    std::istream& input,
    std::string& message,
    std::string& error
)
{
    std::array<unsigned char, 4> header{};
    input.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto headerBytes = input.gcount();

    if (headerBytes == 0 && input.eof()) {
        return MessageReadStatus::EndOfStream;
    }
    if (headerBytes != static_cast<std::streamsize>(header.size())) {
        error = "Truncated native messaging length header";
        return MessageReadStatus::Error;
    }

    const std::uint32_t length =
        static_cast<std::uint32_t>(header[0])
        | (static_cast<std::uint32_t>(header[1]) << 8)
        | (static_cast<std::uint32_t>(header[2]) << 16)
        | (static_cast<std::uint32_t>(header[3]) << 24);

    if (length > kMaximumNativeMessageBytes) {
        error = "Native messaging payload exceeds the 1 MiB limit";
        return MessageReadStatus::Error;
    }

    message.assign(length, '\0');
    if (length > 0) {
        input.read(message.data(), static_cast<std::streamsize>(length));
        if (input.gcount() != static_cast<std::streamsize>(length)) {
            error = "Truncated native messaging payload";
            message.clear();
            return MessageReadStatus::Error;
        }
    }

    return MessageReadStatus::Message;
}

bool writeNativeMessage(
    std::ostream& output,
    const std::string& message,
    std::string& error
)
{
    if (message.size() > kMaximumNativeMessageBytes
        || message.size() > std::numeric_limits<std::uint32_t>::max()) {
        error = "Native messaging response exceeds the 1 MiB limit";
        return false;
    }

    const auto length = static_cast<std::uint32_t>(message.size());
    const std::array<unsigned char, 4> header{
        static_cast<unsigned char>(length & 0xff),
        static_cast<unsigned char>((length >> 8) & 0xff),
        static_cast<unsigned char>((length >> 16) & 0xff),
        static_cast<unsigned char>((length >> 24) & 0xff),
    };

    output.write(reinterpret_cast<const char*>(header.data()), header.size());
    output.write(message.data(), static_cast<std::streamsize>(message.size()));
    output.flush();
    if (!output) {
        error = "Could not write native messaging response";
        return false;
    }
    return true;
}

} // namespace aot
