#pragma once
#include <functional>
void RunGameKeyboardInputTests(
    const std::function<void(bool, const char *)> &check);
