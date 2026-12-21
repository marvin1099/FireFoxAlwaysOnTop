#include "aot/platform.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

bool readProperty(
    Display* display,
    Window window,
    Atom property,
    Atom requestedType,
    Atom& actualType,
    int& actualFormat,
    unsigned long& itemCount,
    unsigned char*& bytes
)
{
    unsigned long bytesAfter = 0;
    bytes = nullptr;
    const int status = XGetWindowProperty(
        display,
        window,
        property,
        0,
        4096,
        False,
        requestedType,
        &actualType,
        &actualFormat,
        &itemCount,
        &bytesAfter,
        &bytes
    );
    return status == Success && bytesAfter == 0;
}

std::vector<unsigned long> readAtomList(
    Display* display,
    Window window,
    Atom property
)
{
    Atom actualType = None;
    int format = 0;
    unsigned long count = 0;
    unsigned char* bytes = nullptr;
    const bool readOk = readProperty(
        display, window, property, XA_ATOM,
        actualType, format, count, bytes
    );

    std::vector<unsigned long> atoms;
    if (readOk && actualType == XA_ATOM && format == 32 && bytes != nullptr) {
        const auto* values = reinterpret_cast<const unsigned long*>(bytes);
        atoms.assign(values, values + count);
    }
    if (bytes != nullptr) {
        XFree(bytes);
    }
    return atoms;
}

std::vector<unsigned long> readWindowList(
    Display* display,
    Window window,
    Atom property
)
{
    Atom actualType = None;
    int format = 0;
    unsigned long count = 0;
    unsigned char* bytes = nullptr;
    const bool readOk = readProperty(
        display, window, property, XA_WINDOW,
        actualType, format, count, bytes
    );

    std::vector<unsigned long> windows;
    if (readOk && actualType == XA_WINDOW && format == 32 && bytes != nullptr) {
        const auto* values = reinterpret_cast<const unsigned long*>(bytes);
        windows.assign(values, values + count);
    }
    if (bytes != nullptr) {
        XFree(bytes);
    }
    return windows;
}

std::vector<unsigned long> readCardinals(
    Display* display,
    Window window,
    Atom property
)
{
    Atom actualType = None;
    int format = 0;
    unsigned long count = 0;
    unsigned char* bytes = nullptr;
    const bool readOk = readProperty(
        display, window, property, XA_CARDINAL,
        actualType, format, count, bytes
    );

    std::vector<unsigned long> values;
    if (readOk && actualType == XA_CARDINAL && format == 32 && bytes != nullptr) {
        const auto* raw = reinterpret_cast<const unsigned long*>(bytes);
        values.assign(raw, raw + count);
    }
    if (bytes != nullptr) {
        XFree(bytes);
    }
    return values;
}

bool windowContainsPoint(
    Display* display,
    Window root,
    Window window,
    int rootX,
    int rootY
)
{
    XWindowAttributes attributes{};
    if (XGetWindowAttributes(display, window, &attributes) == 0
        || attributes.map_state != IsViewable) {
        return false;
    }

    int windowRootX = 0;
    int windowRootY = 0;
    Window child = None;
    if (!XTranslateCoordinates(
            display, window, root, 0, 0,
            &windowRootX, &windowRootY, &child)) {
        return false;
    }

    const Atom frameExtentsAtom =
        XInternAtom(display, "_NET_FRAME_EXTENTS", True);
    const auto extents = frameExtentsAtom == None
        ? std::vector<unsigned long>{}
        : readCardinals(display, window, frameExtentsAtom);
    const long left = extents.size() >= 4 ? static_cast<long>(extents[0]) : 0;
    const long right = extents.size() >= 4 ? static_cast<long>(extents[1]) : 0;
    const long top = extents.size() >= 4 ? static_cast<long>(extents[2]) : 0;
    const long bottom = extents.size() >= 4 ? static_cast<long>(extents[3]) : 0;

    const long x = rootX;
    const long y = rootY;
    const long frameLeft = static_cast<long>(windowRootX) - left;
    const long frameTop = static_cast<long>(windowRootY) - top;
    const long frameRight =
        static_cast<long>(windowRootX) + attributes.width + right;
    const long frameBottom =
        static_cast<long>(windowRootY) + attributes.height + bottom;
    return x >= frameLeft && x < frameRight
        && y >= frameTop && y < frameBottom;
}

Window windowUnderPointer(
    Display* display,
    Window root,
    Atom clientListAtom,
    int rootX,
    int rootY
)
{
    // EWMH client lists are ordered from bottom to top. Walking backwards
    // selects the topmost managed client whose client/frame geometry contains
    // the pointer, including clicks on server-side decorations.
    const auto clients = readWindowList(display, root, clientListAtom);
    for (auto iterator = clients.rbegin(); iterator != clients.rend(); ++iterator) {
        const Window candidate = static_cast<Window>(*iterator);
        if (windowContainsPoint(display, root, candidate, rootX, rootY)) {
            return candidate;
        }
    }
    return None;
}

bool containsAtom(const std::vector<unsigned long>& atoms, Atom wanted)
{
    return std::find(atoms.begin(), atoms.end(), wanted) != atoms.end();
}

bool windowIsAbove(Display* display, Window window, Atom stateAtom, Atom aboveAtom)
{
    return containsAtom(readAtomList(display, window, stateAtom), aboveAtom);
}

std::string windowTitle(Display* display, Window window)
{
    const Atom nameAtom = XInternAtom(display, "_NET_WM_NAME", True);
    const Atom utf8Atom = XInternAtom(display, "UTF8_STRING", True);
    if (nameAtom == None || utf8Atom == None) {
        return {};
    }

    Atom actualType = None;
    int format = 0;
    unsigned long count = 0;
    unsigned char* bytes = nullptr;
    const bool readOk = readProperty(
        display, window, nameAtom, utf8Atom,
        actualType, format, count, bytes
    );
    std::string title;
    if (readOk && actualType == utf8Atom && format == 8 && bytes != nullptr) {
        title.assign(reinterpret_cast<const char*>(bytes), count);
    }
    if (bytes != nullptr) {
        XFree(bytes);
    }
    return title;
}

} // namespace

aot::ToggleResult toggleX11WindowOnTop()
{
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        return aot::failure(
            "Could not connect to the X11 display. Check DISPLAY and X11 "
            "permissions."
        );
    }

    const int screen = DefaultScreen(display);
    const Window root = RootWindow(display, screen);
    const Atom supportedAtom =
        XInternAtom(display, "_NET_SUPPORTED", False);
    const Atom clientListAtom =
        XInternAtom(display, "_NET_CLIENT_LIST_STACKING", False);
    const Atom stateAtom =
        XInternAtom(display, "_NET_WM_STATE", False);
    const Atom aboveAtom =
        XInternAtom(display, "_NET_WM_STATE_ABOVE", False);

    const auto supported = readAtomList(display, root, supportedAtom);
    if (!containsAtom(supported, stateAtom)
        || !containsAtom(supported, aboveAtom)) {
        XCloseDisplay(display);
        return aot::unsupported(
            "The X11 window manager does not advertise the EWMH "
            "_NET_WM_STATE_ABOVE hint."
        );
    }

    Window returnedRoot = None;
    Window returnedChild = None;
    int rootX = 0;
    int rootY = 0;
    int windowX = 0;
    int windowY = 0;
    unsigned int mask = 0;
    const Bool pointerAvailable = XQueryPointer(
        display,
        root,
        &returnedRoot,
        &returnedChild,
        &rootX,
        &rootY,
        &windowX,
        &windowY,
        &mask
    );
    if (!pointerAvailable || returnedChild == None) {
        XCloseDisplay(display);
        return aot::failure("No X11 window is under the pointer.");
    }

    const Window target = windowUnderPointer(
        display, root, clientListAtom, rootX, rootY
    );
    if (target == None) {
        XCloseDisplay(display);
        return aot::failure(
            "Could not resolve the X11 client window under the pointer."
        );
    }

    const bool wasAbove = windowIsAbove(display, target, stateAtom, aboveAtom);
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = target;
    event.xclient.message_type = stateAtom;
    event.xclient.format = 32;
    event.xclient.data.l[0] = 2; // _NET_WM_STATE_TOGGLE
    event.xclient.data.l[1] = static_cast<long>(aboveAtom);
    event.xclient.data.l[2] = 0;
    event.xclient.data.l[3] = 1; // source: application
    event.xclient.data.l[4] = 0;

    const Status sent = XSendEvent(
        display,
        root,
        False,
        SubstructureRedirectMask | SubstructureNotifyMask,
        &event
    );
    XFlush(display);
    XSync(display, False);
    const std::string title = windowTitle(display, target);
    XCloseDisplay(display);

    if (sent == 0) {
        return aot::failure(
            "The X11 window manager did not accept the EWMH state request."
        );
    }
    return aot::success(
        !wasAbove,
        title
    );
}
