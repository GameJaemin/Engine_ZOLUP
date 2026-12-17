#include "ProximityLightComponent.h"

#include "AssetManager.h"
#include "Reflection/TypeRegistry.h"
#include "Component/LightComponent.h"
#include "Component/ParticleSystemComponent.h"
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
	// 임시 스파크. 에디터로 놓은 ParticleSystemComponent가 없을 때만 쓴다.
	constexpr const char* TempSparkEffect = "Game/Content/VFX/Sparks/LampFlickerSpark.particle.json";

	std::uint32_t Mix(std::uint32_t value)
	{
		value ^= value >> 16; value *= 0x7feb352dU;
		value ^= value >> 15; value *= 0x846ca68bU;
		value ^= value >> 16;
		return value;
	}
	float Unit(std::uint32_t seed, std::uint32_t index, std::uint32_t salt)
	{
		return static_cast<float>(Mix(seed ^ Mix(index * 0x9e3779b9U + salt)) & 0xffffffU) / static_cast<float>(0xffffffU);
	}

	/** 램프 메시 전체가 함께 켜지고 꺼지도록 모든 재질 슬롯에 같은 재질을 넣는다. 메시가 없어도 슬롯 0은 넣는다. */
	void SetAllMaterialSlots(StaticMeshComponent& mesh, const std::shared_ptr<const Material>& material)
	{
		const std::size_t slotCount = std::max<std::size_t>(mesh.GetMaterialSlotCount(), 1);
		for (std::size_t slotIndex = 0; slotIndex < slotCount; ++slotIndex) { mesh.SetMaterial(slotIndex, material); }
	}
}

float ProximityLightFlickerScale(float t, std::uint32_t seed)
{
	if (!(t >= 0.0f)) { return 1.0f; }
	// 스티치의 형체가 보이도록 대부분 켜져 있고 짧게 끊긴다. 꺼짐/켜짐이 번갈아 오며
	// 꺼짐은 35~90ms(눈에 보이는 가장 짧은 길이), 켜짐은 대개 120~420ms이고 가끔 40~80ms로 짧아
	// 연달아 두세 번 끊기는 느낌을 낸다. 켜짐 세기는 0.8~1.3배로 흔들린다. 켜짐 비율은 약 75%.
	// 24칸(약 4~5초)짜리 패턴을 끝없이 되풀이한다.
	constexpr std::uint32_t Segments = 24;
	const auto length = [seed](std::uint32_t index)
	{
		const float u = Unit(seed, index, 1U);
		if ((index & 1U) == 0) { return 0.035f + 0.055f * u; }
		return Unit(seed, index, 3U) < 0.3f ? 0.04f + 0.04f * u : 0.12f + 0.30f * u;
	};
	float cycle = 0.0f;
	for (std::uint32_t index = 0; index < Segments; ++index) { cycle += length(index); }
	float local = std::fmod(t, cycle);
	for (std::uint32_t index = 0; index < Segments; ++index)
	{
		const float span = length(index);
		if (local < span || index + 1 == Segments)
		{
			const float level = Unit(seed, index, 2U);
			return (index & 1U) != 0 ? 0.8f + 0.5f * level : 0.08f * level;
		}
		local -= span;
	}
	return 1.0f;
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
	artOffMaterials.clear();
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
		artOffMaterials.clear();
		artVisual = false;
		return 0;
	}
	std::vector<GameObject*> objects{ self };
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		const auto& children = objects[index]->GetChildren();
		objects.insert(objects.end(), children.begin(), children.end());
	}
	// 아트가 램프 메시 아래에 조명을 붙인 경우: 부모 자신과 부모의 다른 자식(갓 같은 형제 메시)도 본다.
	if (GameObject* parent = self->GetParent())
	{
		objects.push_back(parent);
		for (GameObject* sibling : parent->GetChildren())
		{
			if (sibling != self) { objects.push_back(sibling); }
		}
	}
	visualMeshes.clear();
	artOnMaterials.clear();
	artOffMaterials.clear();
	for (GameObject* object : objects)
	{
		if (object->IsPendingDestroy()) { continue; }
		const StaticMeshComponent* mesh = object->GetComponent<StaticMeshComponent>();
		if (!mesh) { continue; }
		// 발광하는 칸만 꺼진 재질로 바꾼다. Off Material이 있으면 그것을, 없으면 원래 재질에서 발광만 0으로 둔 사본을 쓴다.
		std::vector<std::shared_ptr<const Material>> off = mesh->GetMaterials();
		bool emissive = false;
		for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount(); ++slot)
		{
			const std::shared_ptr<const Material>& source = mesh->GetActiveMaterial(slot);
			if (!source || !(source->parameters.emissiveStrength > 0.0f)) { continue; }
			std::shared_ptr<const Material> dark = offMaterial;
			if (!dark)
			{
				// 경로는 원본 그대로 둔다(플레이 중 월드를 직렬화할 때 재질 경로가 있어야 한다).
				auto copy = std::make_shared<Material>(source->GetName(), source->GetPath(), source->parameters);
				copy->parameters.emissiveStrength = 0.0f;
				dark = std::move(copy);
			}
			if (off.size() <= slot) { off.resize(slot + 1); }
			off[slot] = std::move(dark);
			emissive = true;
		}
		if (!emissive) { continue; }
		visualMeshes.push_back(object->GetObjectID());
		artOnMaterials.push_back(mesh->GetMaterials());
		artOffMaterials.push_back(std::move(off));
	}
	artVisual = !visualMeshes.empty();
	appliedVisualLevel = -1;
	ApplyOutput();
	return static_cast<int>(visualMeshes.size());
}

std::uint32_t ProximityLightComponent::FlickerSeed() const
{
	const ObjectID id = GetGameObject() ? GetGameObject()->GetObjectID() : ObjectID{};
	return Mix(static_cast<std::uint32_t>(id.high) ^ static_cast<std::uint32_t>(id.high >> 32)
		^ Mix(static_cast<std::uint32_t>(id.low) ^ static_cast<std::uint32_t>(id.low >> 32)));
}
float ProximityLightComponent::FlickerIntensityAt(float t) const
{
	return GetBaseIntensity() * ProximityLightFlickerScale(t, FlickerSeed());
}
bool ProximityLightComponent::BindSpark()
{
	spark = {};
	GameObject* self = GetGameObject();
	if (!self || !sparks) { return false; }
	ParticleSystemComponent* emitter = nullptr;
	std::vector<GameObject*> objects{ self };
	for (std::size_t index = 0; index < objects.size() && !emitter; ++index)
	{
		if (objects[index]->IsPendingDestroy()) { continue; }
		emitter = objects[index]->GetComponent<ParticleSystemComponent>();
		const auto& children = objects[index]->GetChildren();
		objects.insert(objects.end(), children.begin(), children.end());
	}
	if (!emitter)
	{
		// 임시: 아트가 스파크를 놓기 전까지 Play 월드의 조명에만 붙인다(저장되지 않는다).
		std::shared_ptr<const ParticleEffect> effect = AssetManager::Get().LoadParticleEffect(TempSparkEffect);
		if (!effect) { return false; }
		auto added = std::make_unique<ParticleSystemComponent>();
		emitter = added.get();
		self->AddComponent(std::move(added));
		emitter->SetEffect(std::move(effect));
	}
	emitter->Deactivate();
	spark = emitter->GetGameObject()->GetObjectID();
	sparkLit = true;
	return true;
}

void ProximityLightComponent::ApplyOutput()
{
	if (!GetGameObject()) { return; }
	if (driving)
	{
		if (LightComponent* light = GetGameObject()->GetComponent<LightComponent>()) { light->SetIntensity(outputIntensity); }
	}
	if (spark.IsValid())
	{
		// 스티치 근접 깜빡임 중 다시 켜지는 순간(꺼짐->켜짐), 또는 시나리오가 요청한 순간(RequestSparkBurst)에 한 프레임 방출한다.
		// 에셋의 Burst 간격이 아주 짧아 그 프레임에 한 번 터진다.
		const bool lit = !driving || outputIntensity >= baseIntensity * 0.5f;
		const bool flickerFire = driving && lit && !sparkLit;
		const bool fire = flickerFire || sparkBurstRequested;
		sparkLit = lit;
		sparkBurstRequested = false;
		// 시나리오 스파크는 lamp_burst가 소리를 맡으므로 "spark" 소리는 근접 깜빡임에만 낸다.
		sparkFired = sparkFired || flickerFire;
		if (GameObject* object = GetGameObject()->GetWorld().FindGameObject(spark))
		{
			if (ParticleSystemComponent* emitter = object->GetComponent<ParticleSystemComponent>())
			{
				if (fire) { emitter->Activate(); }
				else { emitter->Deactivate(); }
			}
		}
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
				// 켜짐은 원래 덮어쓴 재질 목록으로 되돌리고, 꺼짐은 발광 칸만 바꾼 목록(BindArtVisual에서 만듦)으로 바꾼다.
				mesh->SetMaterials(level == 2 ? artOnMaterials[index] : artOffMaterials[index]);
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
void ProximityLightComponent::Step(const Vector3& monster, float deltaTime, bool enabled, const PrototypeConfig& config, int monsterRoom, bool darkWhenIdle)
{
	if (!GetGameObject()) { return; }
	const Vector3 position = GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
	bool inRange = false;
	if (mode == ProximityLightMode::Room && room >= 0) { inRange = monsterRoom == room; }
	else
	{
		const bool sameFloor = config.FloorAt(position.y) == config.FloorAt(monster.y);
		// 조명과 스티치가 서로 다른 방(Room Area)에 있으면 벽 너머라 반경 안이어도 반응하지 않는다.
		const bool otherRoom = room >= 0 && monsterRoom >= 0 && room != monsterRoom;
		inRange = sameFloor && !otherRoom && PrototypeMath::Distance(position, monster) <= darkRadius;
	}
	if (proximityEnabled && reactToStitch && enabled && inRange)
	{
		BeginDrive();
		elapsed += deltaTime;
		// 스티치가 범위 안에 있는 동안 계속 깜빡인다(꺼진 채로 남지 않는다). 시나리오 lightoff로 꺼진 조명은 enabled=false로 와서 여기 오지 않는다.
		dark = false;
		outputIntensity = FlickerIntensityAt(elapsed);
	}
	else if (darkWhenIdle)
	{
		// 시나리오로 꺼진 조명(lightoff): 꺼진 채로 둔다.
		BeginDrive();
		elapsed = 0.0f;
		dark = true;
		outputIntensity = 0.0f;
	}
	else { Reset(); }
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
	if (!registry.AddField<ProximityLightComponent>("sparks", &ProximityLightComponent::GetSparks, &ProximityLightComponent::SetSparks, { .displayName = "Flicker Sparks (임시)" })) { return false; }
	return registry.AddField<ProximityLightComponent>("offMaterial", &ProximityLightComponent::GetOffMaterial, &ProximityLightComponent::SetOffMaterial, { .displayName = "Art Off Material" });
}
