#include "EditorSelection.h"

#include "GameObject.h"
#include "World.h"

EditorSelection::~EditorSelection()
{
	SetWorld(nullptr);
}

bool EditorSelection::SetWorld(World* newWorld)
{
	if (newWorld == observedWorld) { return true; }

	std::uint64_t newSubscriptionId = 0;
	if (newWorld != nullptr)
	{
		newSubscriptionId = newWorld->SubscribeGameObjectDestroying([this](const GameObject& gameObject) noexcept
		{
			if (&gameObject == selectedGameObject)
			{
				ClearSelection();
			}
		});

		if (newSubscriptionId == 0) { return false; }
	}

	ClearSelection();
	if (observedWorld != nullptr)
	{
		observedWorld->UnsubscribeGameObjectDestroying(destroyingSubscriptionId);
	}

	observedWorld = newWorld;
	destroyingSubscriptionId = newSubscriptionId;

	return true;
}

bool EditorSelection::Select(GameObject* gameObject)
{
	if (observedWorld == nullptr || !observedWorld->ContainsGameObject(gameObject)) { return false; }
	if (gameObject->IsPendingDestroy()) { return false; }

	if (selectedGameObject != gameObject)
	{
		selectedGameObject = gameObject;
		++selectionVersion;
	}
	return true;
}

void EditorSelection::ClearSelection() noexcept
{
	if (selectedGameObject == nullptr) { return; }

	selectedGameObject = nullptr;
	++selectionVersion;
}
