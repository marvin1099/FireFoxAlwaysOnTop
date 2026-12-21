#include "aot/kwin_script.hpp"
#include "aot/native_messaging.hpp"
#include "aot/platform.hpp"
#include "aot/result.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string frame(const std::string& payload)
{
    const auto length = static_cast<std::uint32_t>(payload.size());
    std::string encoded{
        static_cast<char>(length & 0xff),
        static_cast<char>((length >> 8) & 0xff),
        static_cast<char>((length >> 16) & 0xff),
        static_cast<char>((length >> 24) & 0xff),
    };
    encoded += payload;
    return encoded;
}

void testNativeMessageRead()
{
    std::istringstream input(frame("{\"toggle\":true}"));
    std::string message;
    std::string error;
    const auto status = aot::readNativeMessage(input, message, error);
    require(status == aot::MessageReadStatus::Message, "valid frame was rejected");
    require(message == "{\"toggle\":true}", "frame payload changed");
    require(error.empty(), "valid frame produced an error");

    const auto eof = aot::readNativeMessage(input, message, error);
    require(eof == aot::MessageReadStatus::EndOfStream, "EOF was not detected");
}

void testNativeMessageRejectsTruncationAndOversize()
{
    std::istringstream partialHeader(std::string("\x03\x00", 2));
    std::string message;
    std::string error;
    require(
        aot::readNativeMessage(partialHeader, message, error)
            == aot::MessageReadStatus::Error,
        "partial header was accepted"
    );

    const auto oversizeLength = aot::kMaximumNativeMessageBytes + 1U;
    std::istringstream oversized(frame(std::string(oversizeLength, 'x')));
    error.clear();
    require(
        aot::readNativeMessage(oversized, message, error)
            == aot::MessageReadStatus::Error,
        "oversized frame was accepted"
    );
    require(
        error.find("1 MiB") != std::string::npos,
        "oversized frame did not explain its limit"
    );

    std::istringstream truncatedPayload(frame("abc").substr(0, 5));
    error.clear();
    require(
        aot::readNativeMessage(truncatedPayload, message, error)
            == aot::MessageReadStatus::Error,
        "truncated payload was accepted"
    );
}

void testNativeMessageWrite()
{
    std::ostringstream output;
    std::string error;
    require(
        aot::writeNativeMessage(output, "{\"status\":\"ok\"}", error),
        "response could not be written"
    );

    std::istringstream input(output.str());
    std::string decoded;
    require(
        aot::readNativeMessage(input, decoded, error)
            == aot::MessageReadStatus::Message,
        "written response could not be read"
    );
    require(decoded == "{\"status\":\"ok\"}", "response framing changed payload");
}

void testJsonResultEscaping()
{
    const auto result = aot::success(true, "A \"quoted\" window\n");
    require(
        aot::toJson(result)
            == "{\"status\":\"ok\",\"enabled\":true,"
               "\"title\":\"A \\\"quoted\\\" window\\n\"}",
        "window title was not escaped in JSON"
    );

    const auto unsupported =
        aot::unsupported("Wayland\tcannot control other apps");
    require(
        aot::toJson(unsupported)
            == "{\"status\":\"unsupported\","
               "\"message\":\"Wayland\\tcannot control other apps\"}",
        "unsupported response did not have a safe JSON representation"
    );
}

void testWaylandDetection()
{
    require(aot::isWaylandSession("wayland", nullptr), "Wayland session type missed");
    require(aot::isWaylandSession(nullptr, "wayland-0"), "Wayland display missed");
    require(!aot::isWaylandSession("x11", nullptr), "X11 was detected as Wayland");
    require(!aot::isWaylandSession(nullptr, ""), "empty display was detected as Wayland");
}

void testKWinScriptContents()
{
    const auto script = aot::makeKWinToggleScript("org.example.Test.p42");
    require(
        script.find("workspace.cursorPos") != std::string::npos,
        "KWin script does not use the compositor cursor position"
    );
    require(
        script.find("workspace.stackingOrder") != std::string::npos,
        "KWin script does not inspect compositor-managed windows"
    );
    require(
        script.find("window.hidden") != std::string::npos,
        "KWin script does not skip hidden windows"
    );
    require(
        script.find("geometry.contains(point)") == std::string::npos
            && script.find("point.x >= geometry.x") != std::string::npos,
        "KWin script does not use compatible numeric geometry checks"
    );
    require(
        script.find("target.keepAbove = enabled") != std::string::npos,
        "KWin script does not set the keepAbove state"
    );
    require(
        script.find("org.example.Test.p42") != std::string::npos,
        "KWin result service was not included"
    );
    require(
        aot::makeKWinToggleScript("org.example.\"Injected")
            .find("org.example.\\\"Injected") != std::string::npos,
        "KWin result service string was not escaped"
    );
}

} // namespace

int main()
{
    try {
        testNativeMessageRead();
        testNativeMessageRejectsTruncationAndOversize();
        testNativeMessageWrite();
        testJsonResultEscaping();
        testWaylandDetection();
        testKWinScriptContents();
    } catch (const std::exception& exception) {
        std::cerr << "Test failure: " << exception.what() << '\n';
        return 1;
    }

    std::cout << "All tests passed.\n";
    return 0;
}
