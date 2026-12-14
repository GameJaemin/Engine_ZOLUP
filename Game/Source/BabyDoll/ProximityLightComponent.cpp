#include "ProximityLightComponent.h"

#include "AssetManager.h"
#include "Reflection/TypeRegistry.h"
#include "Component/LightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Renderer/Material.h"
#include "World.h"

#include <algorithm>
#include <cmath>

namespace
{
	// 방 영역은 바닥에 놓인다. 바닥 조금 아래부터 한 층 높이 안을 그 방으로 본다(층 간격 640cm).
	constexpr float RoomBelow = 60.0f;
	constexpr float RoomStorey = 600.0f;
	constexpr const char* DefaultOffMaterial = "Game/Content/BabyDoll/Materials/LampOff.material.json";

	/** 램프 메시 전체가 함께 켜지고 꺼지도록 모든 재질 슬롯에 같은 재질을 넣는다. 메시가 없어도 슬롯 0은 넣는다. */
	void SetAllMaterialSlots(StaticMeshComponent& mesh, const std::shared_ptr<const Material>& material)
	{
		const std::size_t slotCount = std::max<std::size_t>(mesh.GetMaterialSlotCount(), 1);
		for (std::size_t slotIndex = 0; slotIndex < slotCount; ++slotIndex) { mesh.SetMaterial(slotIndex, material); }
	}
}

int FindProximityLightRoom(const std::vector<ProximityLightRoom>& rooms, const Vector3& p)
{
	int best = -1;
	for (std::size_t index = 0; index < rooms.size(); ++index)
	{
		const ProximityLightRoom& room = rooms[index];
		if (p.y < room.floorY - RoomBelow || p.y > room.floorY + RoomStorey) { continue; }
		const Vector3 local = room.toLocal.TransformPoint(p);
		if (std::abs(local.x) > room.halfExtents.x || std::abs(local.z) > room.halfExtents.z) { continue; }
		if (best >= 0)
		{
			const ProximityLightRoom& current = rooms[static_cast<std::size_t>(best)];
			if (room.floorY < current.floorY) { continue; }
			if (room.floorY == current.floorY && room.area >= current.area) { continue; }
		}
		best = static_cast<int>(index);
	}
	return best;
}

bool ProximityLightComponent::SetDarkRadius(float value)
{
	if (!std::isfinite(value) || value < 50.0f || value > 5000.0f) { return false; }
	darkRadius = value;
	return true;
}
bool ProximityLightComponent::SetFlickerTime(float value)
{
	if (!std::isfinite(value) || value < 0.05f || value > 5.0f) { return false; }
	flickerTime = value;
	return true;
}
float ProximityLightComponent::GetBaseIntensity() const
{
	if (!driving && GetGameObject())
	{
		if (const LightComponent* light = GetGameObject()->GetComponent<LightComponent>()) { return light->GetIntensity(); }
	}
	return baseIntensity;
}
bool ProximityLightComponent::SetBaseIntensity(float value)
{
	if (!std::isfinite(value) || value < 0.0f || value > 20.0f) { return false; }
	// 조명의 Intensity가 기준이라 둘을 함께 바꾼다. 깜빡이는 중이면 끝난 뒤 돌아갈 값만 바꾼다.
	// 이 속성은 저장하지 않는다(isTransient). 값은 조명의 intensity에 저장되므로 불러오는 순서와 상관없다.
	baseIntensity = value;
	if (driving || !GetGameObject()) { return true; }
	if (LightComponent* light = GetGameObject()->GetComponent<LightComponent>()) { light->SetIntensity(value); }
	return true;
}
void ProximityLightComponent::BeginDrive()
{
	if (driving) { return; }
	baseIntensity = GetBaseIntensity();
	driving = true;
}
void ProximityLightComponent::ApplyNetwork(const ProximityLightNetState& state)
{
	// 쉬는 상태(깜빡임 전)는 조명 세기를 건드리지 않는다.
	if (state.elapsed <= 0.0f && !state.dark) { Reset(); return; }
	BeginDrive();
	elapsed = state.elapsed; outputIntensity = state.intensity; dark = state.dark;
	ApplyOutput();
}
bool ProximityLightComponent::SetMode(int value)
{
	if (value != static_cast<int>(ProximityLightMode::Radius) && value != static_cast<int>(ProximityLightMode::Room)) { return false; }
	mode = static_cast<ProximityLightMode>(value);
	return true;
}
bool ProximityLightComponent::SetNoiseVolume(float value)
{
	if (!std::isfinite(value) || value < 0.0f || value > 1.0f) { return false; }
	noiseVolume = value;
	return true;
}
bool ProximityLightComponent::SetNoiseMinDistance(float value)
{
	if (!std::isfinite(value) || value <= 0.0f || value > 99999.0f) { return false; }
	noiseMinDistanceCm = value;
	if (noiseMaxDistanceCm <= value) { noiseMaxDistanceCm = value + 1.0f; }
	return true;
}
bool ProximityLightComponent::SetNoiseMaxDistance(float value)
{
	if (!std::isfinite(value) || value <= 1.0f || value > 100000.0f) { return false; }
	noiseMaxDistanceCm = value;
	if (noiseMinDistanceCm >= value) { noiseMinDistanceCm = value - 1.0f; }
	return true;
}
void ProximityLightComponent::Reset()
{
	elapsed = 0.0f;
	dark = false;
	if (driving)
	{
		// 깜빡이기 전 세기로 조명을 한 번 되돌리고, 다시 조명 Intensity를 기준으로 둔다.
		if (GetGameObject())
		{
			if (LightComponent* light = GetGameObject()->GetComponent<LightComponent>()) { light->SetIntensity(baseIntensity); }
		}
		driving = false;
	}
	baseIntensity = GetBaseIntensity();
	outputIntensity = baseIntensity;
	ApplyOutput();
}

bool ProximityLightComponent::BindEmissiveVisual(GameObject& visual, const std::array<std::shared_ptr<const Material>, 3>& materials)
{
	if (!GetGameObject() || &visual.GetWorld() != &GetGameObject()->GetWorld()) { return false; }
	for (const std::shared_ptr<const Material>& material : materials) { if (!material) { return false; } }
	std::vector<ObjectID> meshes;
	std::vector<GameObject*> objects{ &visual };
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		GameObject* object = objects[index];
		if (object->GetComponent<StaticMeshComponent>()) { meshes.push_back(object->GetObjectID()); }
		objects.insert(objects.end(), object->GetChildren().begin(), object->GetChildren().end());
	}
	if (meshes.empty()) { return false; }
	visualMeshes = std::move(meshes);
	visualMaterials = materials;
	artOnMaterials.clear();
	artVisual = false;
	appliedVisualLevel = -1;
	ApplyOutput();
	return true;
}

int ProximityLightComponent::BindArtVisual()
{
	GameObject* self = GetGameObject();
	if (!self) { return 0; }
	if (!switchArt)
	{
		visualMeshes.clear();
		artOnMaterials.clear();
		artVisual = false;
		return 0;
	}
	if (!offMaterial) { offMaterial = AssetManager::Get().LoadMaterial(DefaultOffMaterial); }
	if (!offMaterial) { return 0; }
	std::vector<GameObject*> objects{ self };
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		const auto& children = objects[index]->GetChildren();
		objects.insert(objects.end(), children.begin(), children.end());
	}
	// 아트가 램프 메시 아래에 조명을 붙인 경우: 부모 오브젝트 자신의 메시만 (형제는 아님).
	if (GameObject* parent = self->GetParent()) { objects.push_back(parent); }
	visualMeshes.clear();
	artOnMaterials.clear();
	for (GameObject* object : objects)
	{
		if (object->IsPendingDestroy()) { continue; }
		if (const StaticMeshComponent* mesh = object->GetComponent<StaticMeshComponent>())
		{
			visualMeshes.push_back(object->GetObjectID());
			artOnMaterials.push_back(mesh->GetMaterials());
		}
	}
	artVisual = !visualMeshes.empty();
	appliedVisualLevel = -1;
	ApplyOutput();
	return static_cast<int>(visualMeshes.size());
}

void ProximityLightComponent::ApplyOutput()
{
	if (!GetGameObject()) { return; }
	if (driving)
	{
		if (LightComponent* light = GetGameObject()->GetComponent<LightComponent>()) { light->SetIntensity(outputIntensity); }
	}
	if (visualMeshes.empty()) { return; }
	World& world = GetGameObject()->GetWorld();
	if (artVisual)
	{
		// 아트 메시는 켜짐(원래 재질)과 꺼짐 두 단계. 깜빡임 동안 세기를 따라 번갈아 바뀐다.
		const int level = outputIntensity > 0.0f && outputIntensity >= baseIntensity * 0.5f ? 2 : 0;
		if (level == appliedVisualLevel) { return; }
		for (std::size_t index = 0; index < visualMeshes.size(); ++index)
		{
			GameObject* object = world.FindGameObject(visualMeshes[index]);
			if (!object || object->IsPendingDestroy()) { continue; }
			if (StaticMeshComponent* mesh = object->GetComponent<StaticMeshComponent>())
			{
				// 켜짐은 원래 덮어쓴 재질 목록으로 되돌리고, 꺼짐은 아트 메시의 모든 슬롯을 끈 재질로 바꾼다.
				if (level == 2) { mesh->SetMaterials(artOnMaterials[index]); }
				else { SetAllMaterialSlots(*mesh, offMaterial); }
			}
		}
		appliedVisualLevel = level;
		return;
	}
	const int level = outputIntensity <= 0.0f ? 0 : outputIntensity < baseIntensity * 0.5f ? 1 : 2;
	if (level == appliedVisualLevel) { return; }
	for (const ObjectID& id : visualMeshes)
	{
		GameObject* object = world.FindGameObject(id);
		if (!object || object->IsPendingDestroy()) { continue; }
		if (StaticMeshComponent* mesh = object->GetComponent<StaticMeshComponent>()) { SetAllMaterialSlots(*mesh, visualMaterials[level]); }
	}
	appliedVisualLevel = level;
}
void ProximityLightComponent::Step(const Vector3& monster, float deltaTime, bool enabled, const PrototypeConfig& config, int monsterRoom)
{
	if (!GetGameObject()) { return; }
	const Vector3 position = GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
	bool inRange = false;
	if (mode == ProximityLightMode::Room && room >= 0) { inRange = monsterRoom == room; }
	else
	{
		const bool sameFloor = config.FloorAt(position.y) == config.FloorAt(monster.y);
		inRange = sameFloor && PrototypeMath::Distance(position, monster) <= darkRadius;
	}
	if (!proximityEnabled || !reactToStitch || !enabled || !inRange) { Reset(); }
	else
	{
		BeginDrive();
		elapsed += deltaTime;
		dark = elapsed >= flickerTime;
		const int phase = static_cast<int>(elapsed * 20.0f);
		outputIntensity = dark ? 0.0f : baseIntensity * (phase % 3 == 0 ? 1.0f : 0.12f);
	}
	ApplyOutput();
}
bool RegisterPrototypeLightType()
{
	TypeRegistry<Component>& registry = TypeRegistry<Component>::Get();
	if (registry.FindByName("ProximityLightComponent")) { return true; }
	if (!registry.Register<ProximityLightComponent, Component>("ProximityLightComponent")) { return false; }
	if (!registry.AddField<ProximityLightComponent>("mode", &ProximityLightComponent::GetMode, &ProximityLightComponent::SetMode, { .displayName = "Dark By", .enumNames = { "Radius (around the light)", "Room (same Room Area)" } })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("darkRadiusCm", &ProximityLightComponent::GetDarkRadius, &ProximityLightComponent::SetDarkRadius, { .displayName = "Dark Radius (cm)", .dragSpeed = 10.0f, .minValue = 50.0f, .maxValue = 5000.0f })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("flickerTime", &ProximityLightComponent::GetFlickerTime, &ProximityLightComponent::SetFlickerTime, { .minValue = 0.05f, .maxValue = 5.0f })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("baseIntensity", &ProximityLightComponent::GetBaseIntensity, &ProximityLightComponent::SetBaseIntensity, { .displayName = "Base Intensity (= Light Intensity)", .minValue = 0.0f, .maxValue = 20.0f }, true)) { return false; }
	if (!registry.AddField<ProximityLightComponent>("switchArt", &ProximityLightComponent::GetSwitchArt, &ProximityLightComponent::SetSwitchArt, { .displayName = "Switch Art Mesh" })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("reactToStitch", &ProximityLightComponent::GetReactToStitch, &ProximityLightComponent::SetReactToStitch, { .displayName = "React To Stitch" })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("noiseWav", &ProximityLightComponent::GetNoiseWav, &ProximityLightComponent::SetNoiseWav, { .displayName = "조명 WAV (비우면 기본 LampNoise.wav)" })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("noiseVolume", &ProximityLightComponent::GetNoiseVolume, &ProximityLightComponent::SetNoiseVolume, { .displayName = "조명 소리 음량 (0 = 무음)", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("noiseMinDistanceCm", &ProximityLightComponent::GetNoiseMinDistance, &ProximityLightComponent::SetNoiseMinDistance, { .displayName = "조명 소리 최소 거리 (cm)", .dragSpeed = 10.0f, .minValue = 1.0f, .maxValue = 99999.0f })) { return false; }
	if (!registry.AddField<ProximityLightComponent>("noiseMaxDistanceCm", &ProximityLightComponent::GetNoiseMaxDistance, &ProximityLightComponent::SetNoiseMaxDistance, { .displayName = "조명 소리 최대 거리 (cm)", .dragSpeed = 10.0f, .minValue = 2.0f, .maxValue = 100000.0f })) { return false; }
	return registry.AddField<ProximityLightComponent>("offMaterial", &ProximityLightComponent::GetOffMaterial, &ProximityLightComponent::SetOffMaterial, { .displayName = "Art Off Material" });
}
