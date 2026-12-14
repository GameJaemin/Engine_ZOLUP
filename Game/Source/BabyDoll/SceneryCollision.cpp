#include "SceneryCollision.h"

#include "Component/BoxColliderComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "Physics/CollisionProfile.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace SceneryCollision
{
namespace
{
	bool DefineChannel(CollisionChannel channel, std::string_view name)
	{
		CollisionProfile& profile = CollisionProfile::Get();
		if (profile.IsChannelDefined(channel)) { return profile.GetChannelName(channel) == name; }
		return profile.DefineChannel(channel, name, CollisionResponse::Ignore);
	}

	bool DefinePreset(std::string_view name, CollisionChannel channel, std::vector<ChannelResponse> responses)
	{
		CollisionProfile& profile = CollisionProfile::Get();
		if (profile.FindPreset(name)) { return true; }
		return profile.DefinePreset({std::string(name), channel, std::move(responses)});
	}

	enum class Role { None, Wall, Prop, Floor };

	Role RoleOf(const BoxColliderComponent& box)
	{
		const std::string_view preset = box.GetCollisionPresetName();
		if (preset == WallPreset) { return Role::Wall; }
		if (preset == PropPreset) { return Role::Prop; }
		if (preset == FloorPreset) { return Role::Floor; }
		return Role::None;
	}

	const BoxColliderComponent* SceneryBox(const GameObject& object)
	{
		if (object.IsPendingDestroy()) { return nullptr; }
		const auto* box = object.GetComponent<BoxColliderComponent>();
		// A simulated body is a physics prop, not scenery, whatever its preset says.
		if (!box || RoleOf(*box) == Role::None) { return nullptr; }
		if (const auto* body = object.GetComponent<RigidBodyComponent>(); body && body->IsSimulatingPhysics()) { return nullptr; }
		return box;
	}
} // namespace

bool Register()
{
	if (!DefineChannel(GroundChannel, "Ground") || !DefineChannel(SoundChannel, "Sound"))
	{
		Log::Write(LogLevel::Error, "SceneryCollision", "Game collision channels Ground/Sound could not be defined");
		return false;
	}
	// Walls stop sound (response Block to Sound); props let it through (the
	// channel default, Ignore). Floors live on the Ground channel.
	return DefinePreset(WallPreset, CollisionChannel::WorldStatic, {{SoundChannel, CollisionResponse::Block}})
		&& DefinePreset(PropPreset, CollisionChannel::WorldStatic, {})
		&& DefinePreset(FloorPreset, GroundChannel, {});
}

bool IsScenery(const GameObject& object)
{
	return SceneryBox(object) != nullptr;
}

Boxes Collect(const World& world)
{
	Boxes result;
	for (const auto& owned : world.GetGameObjects())
	{
		const GameObject& object = *owned;
		const BoxColliderComponent* box = SceneryBox(object);
		const auto* transform = object.GetComponent<TransformComponent>();
		if (!box || !transform || !object.IsActiveInHierarchy()) { continue; }
		const Matrix4x4 matrix = transform->GetWorldMatrix();
		const Vector3 center = box->GetLocalCenter(), half = box->GetLocalHalfExtents();
		Vector3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
		for (int corner = 0; corner < 8; ++corner)
		{
			const Vector3 local{center.x + ((corner & 1) ? half.x : -half.x), center.y + ((corner & 2) ? half.y : -half.y), center.z + ((corner & 4) ? half.z : -half.z)};
			const Vector3 world = matrix.TransformPoint(local);
			low = {(std::min)(low.x, world.x), (std::min)(low.y, world.y), (std::min)(low.z, world.z)};
			high = {(std::max)(high.x, world.x), (std::max)(high.y, world.y), (std::max)(high.z, world.z)};
		}
		const Role role = RoleOf(*box);
		if (role == Role::Floor)
		{
			// The walkable surface is the box's top face over its world footprint.
			GroundPatch patch;
			patch.minimum = {low.x, high.y - 1.0f, low.z};
			patch.maximum = {high.x, high.y + 1.0f, high.z};
			patch.startHeight = patch.endHeight = high.y;
			result.ground.push_back(patch);
			continue;
		}
		PrototypeObstacle obstacle{low, high, true, false, 0.0f, role == Role::Wall};
		obstacle.SetTurnedBox(matrix, center, half);
		result.obstacles.push_back(obstacle);
	}
	return result;
}

void Append(const Boxes& boxes, GameplaySpace& space)
{
	space.obstacles.insert(space.obstacles.end(), boxes.obstacles.begin(), boxes.obstacles.end());
	for (const GroundPatch& patch : boxes.ground)
	{
		space.groundPatches.push_back(patch);
		space.halfWidth = (std::max)({space.halfWidth, std::abs(patch.minimum.x), std::abs(patch.maximum.x)});
		space.halfDepth = (std::max)({space.halfDepth, std::abs(patch.minimum.z), std::abs(patch.maximum.z)});
	}
}
} // namespace SceneryCollision
