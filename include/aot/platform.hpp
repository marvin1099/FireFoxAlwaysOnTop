#pragma once

#include "aot/result.hpp"

namespace aot {

ToggleResult toggleWindowOnTop();

bool isWaylandSession(const char* sessionType, const char* waylandDisplay);

} // namespace aot
