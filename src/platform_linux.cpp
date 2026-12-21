#include "aot/platform.hpp"

#include <cstdlib>

#ifdef AOT_HAVE_QT_DBUS
aot::ToggleResult toggleKWinWayland();
#endif

aot::ToggleResult toggleX11WindowOnTop();

namespace aot {

ToggleResult toggleWindowOnTop()
{
    if (isWaylandSession(
            std::getenv("XDG_SESSION_TYPE"),
            std::getenv("WAYLAND_DISPLAY"))) {
#ifdef AOT_HAVE_QT_DBUS
        return toggleKWinWayland();
#else
        return unsupported(
            "This is a Wayland session. KDE Plasma support was not built "
            "(Qt 6 DBus development files were not found); other Wayland "
            "compositors do not expose a standard cross-application "
            "always-on-top API."
        );
#endif
    }

    if (std::getenv("DISPLAY") == nullptr) {
        return unsupported(
            "No X11 display is available. Wayland support is limited to "
            "KDE Plasma with the optional KWin backend."
        );
    }
    return toggleX11WindowOnTop();
}

} // namespace aot
