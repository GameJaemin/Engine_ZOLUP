#pragma once
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"
#include "DoorComponent.h"
#include "ObjectSoundComponent.h"
#include "CheckpointIO.h"
#include "BabyDollApplication.h"
#include "Paths.h"
#include <functional>
#include <fstream>
#include <cstdio>
#include <chrono>

void RunChapterTests(const std::function<void(bool,const char*)>& check);
