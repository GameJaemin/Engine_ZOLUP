#include "PrefabInstanceComponent.h"

bool PrefabInstanceComponent::SetPrefabPath(const std::string& path)
{
	if (path.empty()) { return false; }

	prefabPath = path;
	return true;
}
