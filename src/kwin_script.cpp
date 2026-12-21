#include "aot/kwin_script.hpp"

#include "aot/result.hpp"

namespace aot {

std::string makeKWinToggleScript(const std::string& resultService)
{
    return
        "const resultService = \"" + jsonEscape(resultService) + "\";\n"
        "const resultPath = \"/org/mozilla/always_on_top/Result\";\n"
        "const resultInterface = \"org.mozilla.always_on_top.Result\";\n"
        "function report(ok, enabled, title, message) {\n"
        "    callDBus(resultService, resultPath, resultInterface, \"completed\", "
        "ok, enabled, title, message);\n"
        "}\n"
        "try {\n"
        "const point = workspace.cursorPos;\n"
        "const windows = workspace.stackingOrder;\n"
        "let target = null;\n"
        "for (let i = windows.length - 1; i >= 0; --i) {\n"
        "    const window = windows[i];\n"
        "    if (!window || window.deleted || window.hidden || "
        "window.minimized || window.specialWindow) {\n"
        "        continue;\n"
        "    }\n"
        "    const geometry = window.frameGeometry;\n"
        "    if (point.x >= geometry.x && point.x < geometry.x + geometry.width "
        "&& point.y >= geometry.y && point.y < geometry.y + geometry.height) {\n"
        "        target = window;\n"
        "        break;\n"
        "    }\n"
        "}\n"
        "if (!target) {\n"
        "    report(false, false, \"\", \"No eligible window is under the pointer\");\n"
        "} else {\n"
        "    const enabled = !target.keepAbove;\n"
        "    target.keepAbove = enabled;\n"
        "    report(true, enabled, target.caption, \"\");\n"
        "}\n"
        "} catch (error) {\n"
        "    report(false, false, \"\", \"KWin script error: \" + String(error));\n"
        "}\n";
}

} // namespace aot
