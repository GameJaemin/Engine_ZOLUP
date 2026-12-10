#include "LurePathPreview.h"

#include "AssetManager.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "PrototypeTypes.h"
#include "Renderer/Material.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace
{
	constexpr int BlinkLevels = 16;
	constexpr float BlinkSeconds = 1.6f;         // one soft fade in and out
	constexpr float AlphaLow = 0.12f, AlphaHigh = 0.42f;
	constexpr float BodyHalfWidth = 11.0f;       // cm
	constexpr float HeadHalfWidth = 17.0f, HeadLength = 30.0f;
	constexpr float BodyLift = 2.0f, HeadLift = 2.5f; // above the floor, cm
	constexpr std::size_t MaxSegments = 32;
	constexpr float TurnDegrees = 4.0f;          // a new straight run starts past this bend

	std::vector<std::shared_ptr<const Material>> Levels(const char* path, const char* name)
	{
		std::vector<std::shared_ptr<const Material>> levels;
		const auto base = AssetManager::Get().LoadMaterial(path);
		if (!base) { return levels; }
		for (int index = 0; index < BlinkLevels; ++index)
		{
			MaterialParameters parameters = base->parameters;
			parameters.baseColorAlpha = AlphaLow + (AlphaHigh - AlphaLow) * static_cast<float>(index) / static_cast<float>(BlinkLevels - 1);
			levels.push_back(std::make_shared<const Material>(std::string(name) + " " + std::to_string(index), "", std::move(parameters)));
		}
		return levels;
	}
}

bool LurePathPreview::Initialize(World& targetWorld, const std::shared_ptr<const Model>& quad)
{
	world = &targetWorld;
	if (!quad || quad->meshes.empty()) { return false; }
	mesh = quad->meshes.front();
	bodyLevels = Levels("Game/Content/BabyDoll/Materials/LurePath.material.json", "Lure path");
	headLevels = Levels("Game/Content/BabyDoll/Materials/LurePathHead.material.json", "Lure path head");
	if (bodyLevels.empty() || headLevels.empty()) { return false; }
	head = world->CreateGameObject("Lure path preview head", {});
	if (!head) { return false; }
	auto* headMesh = static_cast<StaticMeshComponent*>(head->AddComponent(std::make_unique<StaticMeshComponent>()));
	if (!headMesh || !headMesh->SetMaterial(0, headLevels.front())) { return false; }
	Hide();
	return true;
}

GameObject* LurePathPreview::Part(std::size_t index)
{
	while (segments.size() <= index)
	{
		GameObject* part = world->CreateGameObject("Lure path preview", {});
		if (!part) { return nullptr; }
		auto* partMesh = static_cast<StaticMeshComponent*>(part->AddComponent(std::make_unique<StaticMeshComponent>()));
		if (!partMesh || !partMesh->SetMaterial(0, bodyLevels[shownLevel < 0 ? 0 : shownLevel])) { return nullptr; }
		segments.push_back(part);
	}
	return segments[index];
}

void LurePathPreview::Place(GameObject& part, const Vector3& from, const Vector3& to, float halfWidth, float lift) const
{
	Vector3 run = to - from;
	run.y = 0.0f;
	const float length = (std::max)(PrototypeMath::Length(run), 0.01f);
	const float yaw = std::atan2(run.x, run.z) * 57.2957795f;
	auto* transform = part.GetComponent<TransformComponent>();
	const Vector3 middle = (from + to) * 0.5f;
	transform->SetPosition({ middle.x, (std::max)(from.y, to.y) + lift, middle.z });
	transform->SetRotation({ 0.0f, yaw, 0.0f });
	// The quad spans +-100cm on x and z.
	transform->SetScale({ halfWidth / 100.0f, 1.0f, length * 0.5f / 100.0f });
	part.GetComponent<StaticMeshComponent>()->SetStaticMesh(mesh);
}

void LurePathPreview::Show(const std::vector<Vector3>& path, const Vector3& facing, float time)
{
	if (!world || !head || path.empty()) { Hide(); return; }
	// Soft blink: alpha eases between AlphaLow and AlphaHigh.
	const float wave = 0.5f - 0.5f * std::cos(time / BlinkSeconds * 6.2831853f);
	const int level = std::clamp(static_cast<int>(std::lround(wave * (BlinkLevels - 1))), 0, BlinkLevels - 1);

	// Straight runs of the path (a wall slide bends it).
	std::vector<std::pair<Vector3, Vector3>> runs;
	std::size_t start = 0;
	const float bend = std::cos(TurnDegrees * 0.01745329252f);
	for (std::size_t index = 2; index < path.size(); ++index)
	{
		Vector3 a = path[start + 1] - path[start], b = path[index] - path[index - 1];
		a.y = b.y = 0.0f;
		const float la = PrototypeMath::Length(a), lb = PrototypeMath::Length(b);
		if (la > 0.001f && lb > 0.001f && a.Dot(b) / (la * lb) < bend)
		{
			runs.push_back({ path[start], path[index - 1] });
			start = index - 1;
		}
	}
	if (path.size() >= 2) { runs.push_back({ path[start], path.back() }); }
	if (runs.size() > MaxSegments)
	{
		// Very wiggly: merge the tail into one run.
		runs[MaxSegments - 1].second = runs.back().second;
		runs.resize(MaxSegments);
	}

	std::size_t used = 0;
	Vector3 direction{ facing.x, 0.0f, facing.z };
	for (const auto& [from, to] : runs)
	{
		Vector3 run = to - from;
		run.y = 0.0f;
		const float length = PrototypeMath::Length(run);
		if (length < 1.0f) { continue; }
		direction = run / length;
		GameObject* part = Part(used);
		if (!part) { break; }
		Place(*part, from, to, BodyHalfWidth, BodyLift);
		++used;
	}
	for (std::size_t index = used; index < segments.size(); ++index)
		segments[index]->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr);

	const float length = PrototypeMath::Length(direction);
	direction = length > 0.001f ? direction / length : Vector3{ 0.0f, 0.0f, 1.0f };
	const Vector3 end = path.back();
	Place(*head, end, end + direction * HeadLength, HeadHalfWidth, HeadLift);

	if (level != shownLevel || used != shownCount || !visible)
	{
		for (std::size_t index = 0; index < used; ++index)
			segments[index]->GetComponent<StaticMeshComponent>()->SetMaterial(0, bodyLevels[level]);
		head->GetComponent<StaticMeshComponent>()->SetMaterial(0, headLevels[level]);
		shownLevel = level;
		shownCount = used;
	}
	visible = true;
}

void LurePathPreview::Hide()
{
	for (GameObject* part : segments) { part->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr); }
	if (head) { head->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr); }
	visible = false;
}
