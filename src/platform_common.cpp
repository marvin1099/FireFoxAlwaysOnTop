#include "aot/platform.hpp"

namespace aot {

bool isWaylandSession(const char* sessionType, const char* waylandDisplay)
{
    const bool explicitlyWayland =
        sessionType != nullptr && std::string(sessionType) == "wayland";
    const bool hasWaylandDisplay =
        waylandDisplay != nullptr && waylandDisplay[0] != '\0';
    return explicitlyWayland || hasWaylandDisplay;
}

} // namespace aot
