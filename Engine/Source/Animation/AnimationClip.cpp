#include "AnimationClip.h"

#include <utility>

AnimationClip::AnimationClip(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}
