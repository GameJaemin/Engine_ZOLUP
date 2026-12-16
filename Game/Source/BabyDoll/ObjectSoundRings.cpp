#include "ObjectSoundRings.h"

#include "AssetManager.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Renderer/Material.h"
#include "World.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float Lift = 4.0f; // cm above the floor, over the player's ring (3 cm)
	// The ripple travels this fast, but one sweep takes at least / at most these seconds.
	constexpr float RippleSpeed = 900.0f; // cm/s
	constexpr float RippleMinSeconds = 0.9f, RippleMaxSeconds = 4.0f;

	void Place(GameObject& object, const Vector3& floor, float radius, const std::shared_ptr<const StaticMesh>& mesh)
	{
		auto* transform = object.GetComponent<TransformComponent>();
		transform->SetPosition({ floor.x, floor.y + Lift, floor.z });
		// The quad spans +-100cm; the band shader keeps the outer edge at the radius.
		const float scale = (std::max)(radius, 1.0f) / 100.0f;
		transform->SetScale({ scale, 1.0f, scale });
		object.GetComponent<StaticMeshComponent>()->SetStaticMesh(mesh);
	}
}

GameObject* ObjectSoundRings::MakePart()
{
	GameObject* object = world->CreateGameObject("Object sound ring", {});
	if (!object) { return nullptr; }
	auto* meshComponent = static_cast<StaticMeshComponent*>(object->AddComponent(std::make_unique<StaticMeshComponent>()));
	if (!meshComponent || !meshComponent->SetMaterial(0, material)) { return nullptr; }
	return object;
}

bool ObjectSoundRings::Initialize(World& targetWorld, const std::shared_ptr<const Model>& quad, const std::shared_ptr<const Material>& ringMaterial)
{
	world = &targetWorld;
	if (!quad || quad->meshes.empty() || !ringMaterial) { return false; }
	mesh = quad->meshes.front();
	material = ringMaterial;
	return true;
}

void ObjectSoundRings::Show(const std::string& key, const Vector3& floor, float radiusCm, float holdSeconds, bool repeating, bool newSound)
{
	if (!world || !mesh || radiusCm < 1.0f) { return; }
	auto ring = std::find_if(rings.begin(), rings.end(), [&](const Ring& r) { return r.key == key; });
	if (ring == rings.end())
	{
		// Reuse a hidden ring before making a new object.
		ring = std::find_if(rings.begin(), rings.end(), [](const Ring& r) { return r.hold <= 0.0f; });
		if (ring == rings.end())
		{
			Ring made;
			made.object = MakePart();
			for (GameObject*& ripple : made.ripples) { ripple = made.object ? MakePart() : nullptr; }
			if (!made.ripples[2]) { return; }
			rings.push_back(made);
			ring = rings.end() - 1;
		}
		ring->key = key;
		ring->age = repeating || newSound ? 0.0f : 1e6f;
	}
	if (newSound) { ring->age = 0.0f; }
	ring->repeating = repeating;
	ring->floor = floor;
	ring->radius = radiusCm;
	ring->hold = (std::max)(ring->hold, holdSeconds);
}

void ObjectSoundRings::Present(float deltaTime)
{
	for (Ring& ring : rings)
	{
		if (!ring.object) { continue; }
		if (ring.hold <= 0.0f)
		{
			ring.object->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr);
			for (GameObject* ripple : ring.ripples) { ripple->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr); }
			ring.key.clear();
			continue;
		}
		Place(*ring.object, ring.floor, ring.radius, mesh);
		// Ripples: each grows from the source to the full radius, then starts again, a third apart.
		const float sweep = std::clamp(ring.radius / RippleSpeed, RippleMinSeconds, RippleMaxSeconds);
		for (int index = 0; index < 3; ++index)
		{
			if (!ring.repeating)
			{
				// One ripple per sound: it spreads once and then stays hidden until the next sound.
				const float phase = ring.age / sweep;
				if (index == 0 && phase < 1.0f) { Place(*ring.ripples[0], ring.floor, ring.radius * phase, mesh); }
				else { ring.ripples[index]->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr); }
				continue;
			}
			const float phase = std::fmod(ring.age / sweep + index / 3.0f, 1.0f);
			Place(*ring.ripples[index], ring.floor, ring.radius * phase, mesh);
		}
		ring.age += deltaTime;
		ring.hold -= deltaTime;
	}
}

void ObjectSoundRings::Clear()
{
	for (Ring& ring : rings) { ring.hold = 0.0f; }
	Present(0.0f);
}
