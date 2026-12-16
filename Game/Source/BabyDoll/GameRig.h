#pragma once
#include "Reflection/TypeRegistry.h"
#include "Component/Component.h"
#include "GameObject.h"
#include "World.h"
#include <string>
#include <string_view>

// Marks the root of an actor that is placed in the map instead of being built
// by code at Play: the player, its camera, Stitch, Stitch's lights, the ambient
// light, the sound ring. Game code looks actors up by role, then their parts by
// child name. Designers may rename the root, move it, swap meshes/materials and
// tune lights; keep the role and the part names.
class GameRigComponent final : public Component
{
public:
	std::string role;
};

namespace GameRig
{
// Root object whose GameRigComponent has this role, or nullptr.
inline GameObject* Find(World& world, std::string_view role)
{
	for (const auto& object : world.GetGameObjects())
		if (!object->IsPendingDestroy())
			if (const auto* rig = object->GetComponent<GameRigComponent>(); rig && rig->role == role) return object.get();
	return nullptr;
}

// First object named `name` in the subtree below `root` (root excluded), or nullptr.
inline GameObject* FindPart(GameObject* root, std::string_view name)
{
	if (!root) return nullptr;
	for (auto* child : root->GetChildren())
	{
		if (child->IsPendingDestroy()) continue;
		if (child->GetName() == name) return child;
		if (auto* found = FindPart(child, name)) return found;
	}
	return nullptr;
}

// First component of type T on `root` or in its subtree (root first), or nullptr.
template <class T>
T* FindInSubtree(GameObject* root)
{
	if (!root || root->IsPendingDestroy()) return nullptr;
	if (auto* found = root->GetComponent<T>()) return found;
	for (auto* child : root->GetChildren())
		if (auto* found = FindInSubtree<T>(child)) return found;
	return nullptr;
}

// The placed actor with this role, or a new one when the map has none yet.
// `created` tells the caller to apply code defaults (authored values win).
inline GameObject* FindOrCreate(World& world, std::string_view role, const std::string& name, bool& created)
{
	created = false;
	if (auto* found = Find(world, role)) return found;
	auto* object = world.CreateGameObject(name, {});
	if (!object) return nullptr;
	auto rig = std::make_unique<GameRigComponent>();
	rig->role = std::string(role);
	object->AddComponent(std::move(rig));
	created = true;
	return object;
}

// Existing child part, or a new child created under `parent`.
inline GameObject* FindOrCreatePart(GameObject* parent, const std::string& name, bool& created)
{
	created = false;
	if (!parent) return nullptr;
	for (auto* child : parent->GetChildren())
		if (!child->IsPendingDestroy() && child->GetName() == name) return child;
	auto* object = parent->GetWorld().CreateGameObject(name, {});
	if (!object || !object->SetParent(parent)) return nullptr;
	created = true;
	return object;
}

// Component of type T on the object, attached when missing.
template <class T>
T* Ensure(GameObject& object, bool& created)
{
	created = false;
	if (auto* found = object.GetComponent<T>()) return found;
	created = true;
	return static_cast<T*>(object.AddComponent(std::make_unique<T>()));
}

inline bool Register(TypeRegistry<Component>& registry)
{
	return registry.Register<GameRigComponent, Component>("GameRigComponent",
			   {.description = "맵에 배치된 액터의 루트 · role로 게임 코드가 찾는다 (player, camera, stitch ...)"}) &&
		registry.AddField<GameRigComponent>("role", [](const GameRigComponent& c) { return c.role; },
			[](GameRigComponent& c, std::string v) { if (v.empty()) return false; c.role = std::move(v); return true; },
			{.displayName = "역할 (코드가 찾는 이름)"});
}
} // namespace GameRig
