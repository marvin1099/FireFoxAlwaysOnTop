#include "aot/kwin_script.hpp"
#include "aot/native_messaging.hpp"
#include "aot/platform.hpp"
#include "aot/result.hpp"

#ifdef __linux__
#include "aot/install.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#endif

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

#ifdef __linux__
class ScopedEnvironmentVariable {
public:
    ScopedEnvironmentVariable(const char* name, const std::string& value)
        : ScopedEnvironmentVariable(name, std::optional<std::string>(value))
    {
    }

    ScopedEnvironmentVariable(const char* name, std::nullopt_t)
        : ScopedEnvironmentVariable(name, std::optional<std::string>{})
    {
    }

    ~ScopedEnvironmentVariable()
    {
        if (previousValue_) {
            ::setenv(name_.c_str(), previousValue_->c_str(), 1);
        } else {
            ::unsetenv(name_.c_str());
        }
    }

    ScopedEnvironmentVariable(const ScopedEnvironmentVariable&) = delete;
    ScopedEnvironmentVariable& operator=(const ScopedEnvironmentVariable&) = delete;

private:
    ScopedEnvironmentVariable(
        const char* name,
        std::optional<std::string> value
    )
        : name_(name)
    {
        const char* previous = std::getenv(name);
        if (previous != nullptr) {
            previousValue_ = previous;
        }
        const int status = value
            ? ::setenv(name, value->c_str(), 1)
            : ::unsetenv(name);
        if (status != 0) {
            throw std::runtime_error(
                std::string("could not set environment variable ") + name
            );
        }
    }

    std::string name_;
    std::optional<std::string> previousValue_;
};

class TemporaryDirectory {
public:
    TemporaryDirectory()
    {
        const auto timestamp = std::chrono::steady_clock::now()
                                   .time_since_epoch()
                                   .count();
        path_ = std::filesystem::temp_directory_path()
            / ("aot-installer-test-" + std::to_string(timestamp));
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    const std::filesystem::path& path() const
    {
        return path_;
    }

private:
    std::filesystem::path path_;
};

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("could not read installed native host manifest");
    }
    return std::string(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    );
}

void testLinuxDefaultManifestDirectories()
{
    TemporaryDirectory temporaryDirectory;
    const auto home = temporaryDirectory.path() / "home";
    const auto xdgConfigHome = temporaryDirectory.path() / "xdg-config";
    ScopedEnvironmentVariable homeVariable("HOME", home.string());
    ScopedEnvironmentVariable xdgVariable(
        "XDG_CONFIG_HOME",
        xdgConfigHome.string()
    );

    std::string error;
    require(
        aot::installFirefoxHost("/opt/always_on_top", error),
        "default Linux host installation failed: " + error
    );

    const auto expectedManifest =
        "{\n"
        "  \"name\": \"always_on_top\",\n"
        "  \"description\": \"Always on Top\",\n"
        "  \"path\": \"/opt/always_on_top\",\n"
        "  \"type\": \"stdio\",\n"
        "  \"allowed_extensions\": "
        "[\"{E6C93316-271E-4b3d-8D7E-FE11B4350AEB}\"]\n"
        "}\n";
    const auto xdgManifest = xdgConfigHome / "mozilla"
        / "native-messaging-hosts" / "always_on_top.json";
    const auto legacyManifest = home / ".mozilla"
        / "native-messaging-hosts" / "always_on_top.json";
    require(
        readFile(xdgManifest) == expectedManifest,
        "default installation did not write the XDG Firefox manifest"
    );
    require(
        readFile(legacyManifest) == expectedManifest,
        "default installation did not write the legacy Firefox manifest"
    );
}

void testLinuxCustomManifestDirectory()
{
    TemporaryDirectory temporaryDirectory;
    const auto home = temporaryDirectory.path() / "home";
    ScopedEnvironmentVariable homeVariable("HOME", home.string());
    ScopedEnvironmentVariable xdgVariable(
        "XDG_CONFIG_HOME",
        (temporaryDirectory.path() / "xdg-config").string()
    );
    const auto customDirectory =
        temporaryDirectory.path() / "librewolf" / "native-messaging-hosts";
    aot::InstallOptions options;
    options.manifestDirectory = customDirectory;

    std::string error;
    require(
        aot::installFirefoxHost(
            "/opt/always_on_top",
            error,
            options
        ),
        "custom Linux host installation failed: " + error
    );

    require(
        std::filesystem::exists(customDirectory / "always_on_top.json"),
        "custom installation did not write the requested manifest"
    );
    require(
        !std::filesystem::exists(
            temporaryDirectory.path() / "xdg-config" / "mozilla"
            / "native-messaging-hosts" / "always_on_top.json"
        ),
        "custom installation also wrote the XDG Firefox manifest"
    );
    require(
        !std::filesystem::exists(
            home / ".mozilla" / "native-messaging-hosts" / "always_on_top.json"
        ),
        "custom installation also wrote the legacy Firefox manifest"
    );
}

void testLinuxBinaryInstallUsesDefaultDirectory()
{
    TemporaryDirectory temporaryDirectory;
    const auto home = temporaryDirectory.path() / "home";
    const auto xdgConfigHome = temporaryDirectory.path() / "xdg-config";
    const auto sourcePath =
        temporaryDirectory.path() / "downloads" / "always_on_top";
    std::filesystem::create_directories(sourcePath.parent_path());
    {
        std::ofstream source(sourcePath, std::ios::binary);
        source << "native host binary";
    }
    std::error_code filesystemError;
    std::filesystem::permissions(
        sourcePath,
        std::filesystem::perms::owner_read
            | std::filesystem::perms::owner_write
            | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace,
        filesystemError
    );
    require(!filesystemError, "could not mark test host executable");

    ScopedEnvironmentVariable homeVariable("HOME", home.string());
    ScopedEnvironmentVariable xdgVariable(
        "XDG_CONFIG_HOME",
        xdgConfigHome.string()
    );
    aot::InstallOptions options;
    options.installBinary = true;

    std::string error;
    require(
        aot::installFirefoxHost(sourcePath, error, options),
        "default binary installation failed: " + error
    );

    const auto installedPath = home / ".local" / "bin" / "always_on_top";
    require(
        readFile(installedPath) == "native host binary",
        "binary was not copied to the default Linux user location"
    );
    require(
        (std::filesystem::status(installedPath).permissions()
         & std::filesystem::perms::owner_exec)
            != std::filesystem::perms::none,
        "installed binary is not executable"
    );
    const auto manifestPath = xdgConfigHome / "mozilla"
        / "native-messaging-hosts" / "always_on_top.json";
    require(
        readFile(manifestPath).find(installedPath.string()) != std::string::npos,
        "default manifest does not point to the installed binary"
    );
}

void testLinuxBinaryInstallUsesCustomDirectory()
{
    TemporaryDirectory temporaryDirectory;
    const auto home = temporaryDirectory.path() / "home";
    const auto sourcePath =
        temporaryDirectory.path() / "downloads" / "always_on_top";
    const auto binaryDirectory = temporaryDirectory.path() / "stable-bin";
    const auto manifestDirectory =
        temporaryDirectory.path() / "librewolf" / "native-messaging-hosts";
    std::filesystem::create_directories(sourcePath.parent_path());
    {
        std::ofstream source(sourcePath, std::ios::binary);
        source << "native host binary";
    }

    ScopedEnvironmentVariable homeVariable("HOME", home.string());
    aot::InstallOptions options;
    options.manifestDirectory = manifestDirectory;
    options.binaryDirectory = binaryDirectory;

    std::string error;
    require(
        aot::installFirefoxHost(sourcePath, error, options),
        "custom binary installation failed: " + error
    );

    const auto installedPath = binaryDirectory / "always_on_top";
    require(
        readFile(installedPath) == "native host binary",
        "binary was not copied to the requested directory"
    );
    const auto manifestPath = manifestDirectory / "always_on_top.json";
    require(
        readFile(manifestPath).find(installedPath.string()) != std::string::npos,
        "custom manifest does not point to the copied binary"
    );
    require(
        !std::filesystem::exists(
            home / ".mozilla" / "native-messaging-hosts" / "always_on_top.json"
        ),
        "custom manifest installation also wrote a default Firefox manifest"
    );
}

void testLinuxDefaultXdgConfigDirectory()
{
    TemporaryDirectory temporaryDirectory;
    const auto home = temporaryDirectory.path() / "home";
    ScopedEnvironmentVariable homeVariable("HOME", home.string());
    ScopedEnvironmentVariable xdgVariable("XDG_CONFIG_HOME", std::nullopt);

    std::string error;
    require(
        aot::installFirefoxHost("/opt/always_on_top", error),
        "Linux host installation without XDG_CONFIG_HOME failed: " + error
    );
    require(
        std::filesystem::exists(
            home / ".config" / "mozilla" / "native-messaging-hosts"
            / "always_on_top.json"
        ),
        "unset XDG_CONFIG_HOME did not fall back to ~/.config"
    );
}
#endif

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
#ifdef __linux__
        testLinuxDefaultManifestDirectories();
        testLinuxCustomManifestDirectory();
        testLinuxBinaryInstallUsesDefaultDirectory();
        testLinuxBinaryInstallUsesCustomDirectory();
        testLinuxDefaultXdgConfigDirectory();
#endif
    } catch (const std::exception& exception) {
        std::cerr << "Test failure: " << exception.what() << '\n';
        return 1;
    }

    std::cout << "All tests passed.\n";
    return 0;
}
