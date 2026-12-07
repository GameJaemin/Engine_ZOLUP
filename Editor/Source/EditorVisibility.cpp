#include "EditorVisibility.h"

#include "GameObject.h"

void EditorVisibility::SetHidden(const GameObject& gameObject, bool hidden)
{
	if (hidden) { hiddenObjectIDs.insert(gameObject.GetObjectID()); }
	else { hiddenObjectIDs.erase(gameObject.GetObjectID()); }
}

bool EditorVisibility::IsHiddenSelf(const GameObject& gameObject) const
{
	return hiddenObjectIDs.contains(gameObject.GetObjectID());
}

bool EditorVisibility::IsHidden(const GameObject& gameObject) const
{
	for (const GameObject* current = &gameObject; current != nullptr; current = current->GetParent())
	{
		if (IsHiddenSelf(*current)) { return true; }
	}
	return false;
}

void EditorVisibility::Clear() noexcept
{
	hiddenObjectIDs.clear();
}
