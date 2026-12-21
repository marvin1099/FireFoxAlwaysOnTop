#include "aot/platform.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>
#include <vector>

namespace {

std::string toUtf8(const std::wstring& value)
{
    if (value.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );
    if (needed <= 0) {
        return {};
    }

    std::string converted(static_cast<std::size_t>(needed), '\0');
    const int written = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        converted.data(),
        needed,
        nullptr,
        nullptr
    );
    if (written != needed) {
        return {};
    }
    return converted;
}

std::string windowTitle(HWND window)
{
    const int length = GetWindowTextLengthW(window);
    if (length <= 0) {
        return {};
    }

    std::vector<wchar_t> title(static_cast<std::size_t>(length) + 1);
    const int copied = GetWindowTextW(window, title.data(), length + 1);
    if (copied <= 0) {
        return {};
    }
    return toUtf8(std::wstring(title.data(), static_cast<std::size_t>(copied)));
}

} // namespace

aot::ToggleResult aot::toggleWindowOnTop()
{
    POINT pointer{};
    if (!GetCursorPos(&pointer)) {
        return failure("Could not read the Windows pointer position.");
    }

    HWND target = WindowFromPoint(pointer);
    if (target == nullptr) {
        return failure("No window is under the pointer.");
    }
    target = GetAncestor(target, GA_ROOT);
    if (target == nullptr || !IsWindow(target)) {
        return failure("Could not resolve the top-level window under the pointer.");
    }

    const LONG_PTR extendedStyle = GetWindowLongPtrW(target, GWL_EXSTYLE);
    const bool wasAbove = (extendedStyle & WS_EX_TOPMOST) != 0;
    SetLastError(ERROR_SUCCESS);
    if (!SetWindowPos(
            target,
            wasAbove ? HWND_NOTOPMOST : HWND_TOPMOST,
            0,
            0,
            0,
            0,
            SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE)) {
        const DWORD error = GetLastError();
        return failure(
            "SetWindowPos could not change the window's topmost state "
            "(Windows error " + std::to_string(error) + ")."
        );
    }

    return success(!wasAbove, windowTitle(target));
}
