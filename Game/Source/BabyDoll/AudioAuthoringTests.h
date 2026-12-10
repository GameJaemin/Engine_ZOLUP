#pragma once

#include <functional>

class BabyDollApplication;

void RunAudioAuthoringTests(const std::function<void(bool, const char*)>& check);
void RunPlacedLoopAudioTests(BabyDollApplication& app, const std::function<void(bool, const char*)>& check);
