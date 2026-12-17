#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "LurePathPreview.h"
#include "ScenarioStitchActors.h"
#include "PlayerUi.h"
#include "HudProjection.h"
#include <cmath>
#include "GameRig.h"
#include "SoundRingAppearanceComponent.h"
#include "SoundRingOcclusion.h"
#include "ObjectSoundRings.h"
#include "ObjectSoundAuthoring.h"
#include "ScenarioPerformance.h"
#include "BabyDollOnline.h"
#include "ContentSceneState.h"
#include "ScenarioOverlapTriggers.h"
#include "InteractionOverlaps.h"
#include "CheckpointWriter.h"

#include "HeartComponent.h"
#include "HearingComponent.h"
#include "OrbitCameraComponent.h"
#include "ThirdPersonCameraAuthoring.h"
#include "PlayerMoveComponent.h"
#include "PoseAnimatorComponent.h"
#include "StitchBrainComponent.h"
#include "RearCameraComponent.h"
#include "ProximityLightComponent.h"
#include "CaughtCameraComponent.h"
#include "VoxelDollComponent.h"
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "StitchVisualComponent.h"

#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/AudioListenerComponent.h"
#include "Component/CameraComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/LightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/SkinComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Renderer/Material.h"
#include "Renderer/RenderScene.h"
#include "Texture/Texture2D.h"
#include "World.h"

#include <imgui.h>
#include <rapidjson/document.h>

#include <cstdio>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>

namespace
{
	// Characters.json의 art(.prefab.json) 경로가 저장소 콘텐츠 안의 상대 경로인지 확인한다.
	bool CharacterArtPath(const std::string& value)
	{
		return value.starts_with("Game/Content/") && value.ends_with(".prefab.json") &&
			value.find("..") == std::string::npos && value.find_first_of("\\:") == std::string::npos &&
			value.find('\0') == std::string::npos;
	}
	std::vector<ObjectID> SnapshotObjects(const World& world)
	{
		std::vector<ObjectID> ids;for(const auto& object:world.GetGameObjects())ids.push_back(object->GetObjectID());return ids;
	}
	constexpr float FixedStep = BabyDollApplication::SimulationStep;

	template <typename T>
	T* Attach(GameObject& object)
	{
		std::unique_ptr<T> component = std::make_unique<T>();
		T* result = component.get();
		object.AddComponent(std::move(component));
		return result;
	}

	Vector3 ModelPoint(const Vector3& point, const Matrix4x4& matrix)
	{
		return { point.x * matrix.m[0][0] + point.y * matrix.m[1][0] + point.z * matrix.m[2][0] + matrix.m[3][0], point.x * matrix.m[0][1] + point.y * matrix.m[1][1] + point.z * matrix.m[2][1] + matrix.m[3][1], point.x * matrix.m[0][2] + point.y * matrix.m[1][2] + point.z * matrix.m[2][2] + matrix.m[3][2] };
	}
}

BabyDollApplication::BabyDollApplication() = default;
BabyDollApplication::~BabyDollApplication() = default;

void BabyDollApplication::RegisterContentObjects(const std::vector<ObjectID>& before)
{
	for(const auto& object:world->GetGameObjects())
	{
		if(std::find(before.begin(),before.end(),object->GetObjectID())!=before.end())continue;
		contentBuildObjects.push_back(object->GetObjectID());
		GameObject* root=object.get();while(root->GetParent())root=root->GetParent();
		if(std::find(authoringRoots.begin(),authoringRoots.end(),root->GetObjectID())==authoringRoots.end())authoringRoots.push_back(root->GetObjectID());
	}
}

// A box part whose material comes from a file, so the part can be saved in the map.
GameObject* BabyDollApplication::RigBox(const std::string& name, const Vector3& center, const Vector3& size, const std::string& materialPath, GameObject* parent)
{
	auto material = AssetManager::Get().LoadMaterial(materialPath);
	if (!material) { return nullptr; }
	Transform transform;
	transform.position = center;
	transform.scale = size / 100.0f;
	GameObject* object = InstantiateModel(*world, boxModel, { material }, { name, transform });
	if (object && parent) { object->SetParent(parent); }
	return object;
}

GameObject* BabyDollApplication::Box(const std::string& name, const Vector3& center, const Vector3& size, const Vector3& color, GameObject* parent, bool collides)
{
	MaterialParameters parameters;
	const float gray=0.26f+0.5f*(color.x*0.21f+color.y*0.72f+color.z*0.07f);
	parameters.baseColor = name.find("Key")!=std::string::npos ? color : Vector3{gray,gray,gray};
	parameters.metallic = 0.0f;
	parameters.roughness = 0.95f;
	const std::shared_ptr<const Material> material = std::make_shared<const Material>(name, std::string(), std::move(parameters));
	Transform transform;
	transform.position = center;
	transform.scale = size / 100.0f;
	GameObject* object = InstantiateModel(*world, boxModel, { material }, { name, transform });
	if (object && parent) { object->SetParent(parent); }
	if (object && collides) { Attach<BoxColliderComponent>(*object); }
	if (object && !parent && collectingContent) { authoringRoots.push_back(object->GetObjectID()); }
	return object;
}

namespace
{
	bool ValidateCharacterModel(const Model& model, const BabyDollCharacter& character, const std::string& name)
	{
		for (const auto& [role, clip] : character.clips)
		{
			if (std::count_if(model.animations.begin(), model.animations.end(),
				[&](const auto& animation) { return animation->GetName() == clip && animation->duration > 0.0f; }) == 1) { continue; }
			// Art-pending roles are optional. A later export with this same clip
			// name becomes playable without changing the game code.
			if(name=="Player"&&(role=="caught"||role=="pickup"||role=="carryArms"||role=="carryIdle"||role=="carryWalk"||role=="carryRun"||role=="putDown"||role=="interactCarry"))continue;
			Log::Write(LogLevel::Error, "BabyDoll Character", name + ": " + role + " requires one playable clip named " + clip);
			return false;
		}
		if (!character.anchorNode.empty() && std::count_if(model.sceneNodes.begin(), model.sceneNodes.end(),
			[&](const auto& node) { return node.name == character.anchorNode; }) != 1)
		{
			Log::Write(LogLevel::Error, "BabyDoll Character", name + ": missing or ambiguous anchor " + character.anchorNode);
			return false;
		}
		return true;
	}

	/** root 아래 메시 객체마다 지금 덮어쓴 재질 목록을 records에 더한다. Art 프리팹이 덮어쓴 재질(털)을 기억해 ApplyArtFur가 되돌릴 때 쓴다. */
	void RecordArtMaterials(GameObject* root, std::vector<ArtMaterialRecord>& records)
	{
		std::vector<GameObject*> pending{ root };
		for (std::size_t index = 0; index < pending.size(); ++index)
		{
			const auto& children = pending[index]->GetChildren();
			pending.insert(pending.end(), children.begin(), children.end());
			if (const auto* meshComponent = pending[index]->GetComponent<StaticMeshComponent>())
				records.push_back({ pending[index]->GetObjectID(), meshComponent->GetMaterials() });
		}
	}

	/**
	 * root 아래 메시에서 Art 프리팹이 덮어쓴 재질 슬롯을 기록한 재질(furOn) 또는 모델 원래 재질로 바꾼다.
	 * records에 없는 객체와 덮어쓰지 않았던 슬롯은 그대로 둔다.
	 */
	void ApplyArtFur(GameObject* root, const std::vector<ArtMaterialRecord>& records, bool furOn)
	{
		if (!root) { return; }
		std::vector<GameObject*> pending{ root };
		for (std::size_t index = 0; index < pending.size(); ++index)
		{
			const auto& children = pending[index]->GetChildren();
			pending.insert(pending.end(), children.begin(), children.end());
			auto* meshComponent = pending[index]->GetComponent<StaticMeshComponent>();
			const auto record = std::find_if(records.begin(), records.end(), [&](const ArtMaterialRecord& row) { return row.object == pending[index]->GetObjectID(); });
			if (!meshComponent || record == records.end()) { continue; }
			for (std::size_t slot = 0; slot < record->materials.size(); ++slot)
				if (record->materials[slot]) { (void)meshComponent->SetMaterial(slot, furOn ? record->materials[slot] : nullptr); }
		}
	}

	void LogCharacter(const BabyDollCharacter& character, const std::string& name)
	{
		Log::Write(LogLevel::Info, "BabyDoll Character", name + " art: " + character.artPath);
		for (const auto& [role, clip] : character.clips)
			Log::Write(LogLevel::Info, "BabyDoll Character", name + " " + role + " -> " + clip);
	}

	std::pair<Vector3, Vector3> CharacterBounds(const Model& model)
	{
		Vector3 minimum{1e9f, 1e9f, 1e9f}, maximum{-1e9f, -1e9f, -1e9f};
		for (const auto& node : model.sceneNodes)
		{
			if (!node.mesh) { continue; }
			Matrix4x4 matrix = node.localTransform.ToMatrix();
			for (auto parent = node.parent; parent; parent = model.sceneNodes[*parent].parent)
				matrix = matrix * model.sceneNodes[*parent].localTransform.ToMatrix();
			for (const auto& vertex : model.meshes[*node.mesh]->vertices)
			{
				const auto p = ModelPoint(vertex.position, matrix);
				minimum = {(std::min)(minimum.x, p.x), (std::min)(minimum.y, p.y), (std::min)(minimum.z, p.z)};
				maximum = {(std::max)(maximum.x, p.x), (std::max)(maximum.y, p.y), (std::max)(maximum.z, p.z)};
			}
		}
		return {minimum, maximum};
	}
}

bool LoadBabyDollCharacters(const std::filesystem::path& path, BabyDollCharacters& characters)
{
	BabyDollCharacters candidate;
	std::error_code error;
	if (!std::filesystem::exists(path, error))
	{
		if (!error) { characters = {}; }
		return !error;
	}
	std::ifstream file(path, std::ios::binary);
	const std::string json((std::istreambuf_iterator<char>(file)), {});
	rapidjson::Document doc;
	if (doc.Parse(json.c_str()).HasParseError() || !doc.IsObject() || !doc.HasMember("version")
		|| !doc["version"].IsInt() || doc["version"].GetInt() != 1) { return false; }
	const auto read = [&](const char* name, BabyDollCharacter& character, bool stitch)
	{
		const auto roles = BabyDollCharacterRoles(stitch);
		if (!doc.HasMember(name)) { return true; }
		const auto& row = doc[name];
		// 겉모습(모델과 재질)은 art의 Art 프리팹이 정한다. 예전 model, materials 칸은 받지 않는다.
		if (!row.IsObject() || !row.HasMember("art") || !row["art"].IsString() || row.HasMember("model") || row.HasMember("materials")
			|| !row.HasMember("clips") || !row["clips"].IsObject()) { return false; }
		character.artPath.assign(row["art"].GetString(), row["art"].GetStringLength());
		if (!CharacterArtPath(character.artPath)) { return false; }
		const auto& bindings = row["clips"];
		for (auto clip = bindings.MemberBegin(); clip != bindings.MemberEnd(); ++clip)
		{
			const std::string role = clip->name.GetString();
			if (std::find(roles.begin(), roles.end(), role) == roles.end() || !clip->value.IsString()
				|| clip->value.GetStringLength() == 0 || !character.clips.emplace(role, clip->value.GetString()).second) { return false; }
		}
		for (const char* required : {"idle", "walk", "run"})
			if (!character.clips.contains(required)) { return false; }
		if (row.HasMember("anchor"))
		{
			if (!row["anchor"].IsString()) { return false; }
			character.anchorNode = row["anchor"].GetString();
		}
		if(row.HasMember("headAnchor")){if(!row["headAnchor"].IsString())return false;character.headAnchorNode=row["headAnchor"].GetString();}
		if(row.HasMember("carryArmsTime")){if(!row["carryArmsTime"].IsNumber())return false;character.carryArmsTime=row["carryArmsTime"].GetFloat();if(!std::isfinite(character.carryArmsTime)||character.carryArmsTime<0||character.carryArmsTime>60)return false;}
		if(row.HasMember("headCarryOffset")){if(!row["headCarryOffset"].IsNumber())return false;character.headCarryOffset=row["headCarryOffset"].GetFloat();if(!std::isfinite(character.headCarryOffset)||std::abs(character.headCarryOffset)>200)return false;}
		const auto number = [&](const char* key, float& target, float low, float high)
		{
			if (!row.HasMember(key) || !row[key].IsNumber()) { return false; }
			target = row[key].GetFloat();
			return std::isfinite(target) && target >= low && target <= high;
		};
		const auto optionalNumber = [&](const char* key, float& target, float low, float high)
		{
			return !row.HasMember(key) || number(key, target, low, high);
		};
		// 크기와 놓는 위치는 Art 프리팹이 정한다. 예전 height, groundOffset 칸은 받지 않는다.
		return !row.HasMember("height") && !row.HasMember("groundOffset") && number("yaw", character.yaw, -360, 360)
			&& optionalNumber("fidgetMin", character.fidgetMinSeconds, 0, 600) && optionalNumber("fidgetMax", character.fidgetMaxSeconds, 0, 600)
			&& optionalNumber("tentacleOutSeconds", character.tentacleOutSeconds, 0, 30)
			&& character.fidgetMinSeconds <= character.fidgetMaxSeconds
			&& (!row.HasMember("fullBodyTentaclesOpen") || (row["fullBodyTentaclesOpen"].IsBool()
				&& ((character.fullBodyTentaclesOpen = row["fullBodyTentaclesOpen"].GetBool()), true)));
	};
	if (!read("player", candidate.player, false) || !read("stitch", candidate.stitch, true)) { return false; }
	characters = std::move(candidate);
	return true;
}

bool BabyDollApplication::LoadCharacterContent()
{
	BabyDollCharacters characters;
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/Characters.json", path) ||
		!LoadBabyDollCharacters(path, characters)) { return false; }
	playerCharacter = std::move(characters.player);
	stitchCharacter = std::move(characters.stitch);
	return true;
}

GameObject* BabyDollApplication::PlaceCharacterArt(GameObject& parent, std::string_view partName, const BabyDollCharacter& character,
	const std::string& name, std::vector<ArtMaterialRecord>& records)
{
	// 맵에 넣어 둔 부품이 character.artPath와 같은 프리팹의 인스턴스면 그대로 쓰고, 다르거나 없으면 새로 만든다.
	GameObject* art = GameRig::FindPart(&parent, partName);
	const auto* marker = art ? art->GetComponent<PrefabInstanceComponent>() : nullptr;
	if (art && (!marker || marker->GetPrefabPath() != character.artPath))
	{
		art->SetName(std::string(partName) + " (replaced)");
		(void)art->SetParent(nullptr);
		world->DestroyGameObject(art);
		art = nullptr;
	}
	if (!art)
	{
		const auto prefab = AssetManager::Get().LoadPrefab(character.artPath);
		if (!prefab) { Log::Write(LogLevel::Error, "BabyDoll Character", name + ": could not load art " + character.artPath); return nullptr; }
		art = InstantiatePrefab(*world, *prefab, { std::string(partName), Transform{} });
		if (!art || !art->SetParent(&parent)) { return nullptr; }
		// Art 루트는 부모 바로 아래 원점에 둔다. 크기와 놓는 위치는 Art 안 모델 객체의 Transform이 정한다.
		art->GetComponent<TransformComponent>()->SetTransform(Transform{});
	}
	const AnimationComponent* animation = GameRig::FindInSubtree<AnimationComponent>(art);
	if (!animation || !animation->GetModel())
	{
		Log::Write(LogLevel::Error, "BabyDoll Character", name + ": art " + character.artPath + " has no AnimationComponent with a model");
		return nullptr;
	}
	if (!ValidateCharacterModel(*animation->GetModel(), character, name)) { return nullptr; }
	RecordArtMaterials(art, records);
	return art;
}

bool BabyDollApplication::BuildPlayerCharacter()
{
	playerFurShown.reset();
	GameObject* visual = PlaceCharacterArt(*playerVisual, "Player art", playerCharacter, "Player", playerArtMaterials);
	if (!visual) { return false; }
	AnimationComponent* animation = GameRig::FindInSubtree<AnimationComponent>(visual);
	const std::shared_ptr<const Model> model = animation->GetModel();
	// 크기와 놓는 위치는 Player_Art 안 모델 객체의 Transform이 정한다. 게임은 루트 기준 방향 보정(yaw)만 더한다.
	Transform transform;
	transform.rotation = Quaternion::CreateFromEulerAngles({0, playerCharacter.yaw, 0});
	visual->GetComponent<TransformComponent>()->SetTransform(transform);
	// The placed voxel teddy stays in the map for editing; in play the authored model replaces it.
	if (auto* voxel = playerVisual->GetComponent<VoxelDollComponent>())
	{
		for (const TransformComponent* part : {voxel->GetBody(), voxel->GetHead(), voxel->GetLeftArm(), voxel->GetRightArm(), voxel->GetLeftLeg(), voxel->GetRightLeg()})
			if (GameObject* object = part ? world->FindGameObject(part->GetGameObject()->GetObjectID()) : nullptr)
				object->GetComponent<TransformComponent>()->SetScale({0.00001f, 0.00001f, 0.00001f});
	}
	playerAnimator = Attach<PoseAnimatorComponent>(*animation->GetGameObject());
	if (!playerAnimator->Initialize(model, *animation) || !playerAnimator->Play(playerCharacter.Clip("idle"), 0)) { return false; }
	playerHandAnchor = world->CreateGameObject("Authored player hand anchor", {});
	if (!playerHandAnchor || !playerHandAnchor->SetParent(playerObject)) { return false; }
	playerHandAnchor->GetComponent<TransformComponent>()->SetPosition({31, 76, 0});
	LogCharacter(playerCharacter, "Player");
	return true;
}

GameObject* BabyDollApplication::GetPlayerHandAnchor(int hand)
{
	return playerHandAnchor ? playerHandAnchor : doll->GetHandAnchor(hand);
}

void BabyDollApplication::PresentPlayerCharacter(float deltaTime, float speed)
{
	const auto mode = player->GetMode();
	const auto has = [&](std::string_view name) { return playerCharacter.clips.contains(std::string(name)) && playerAnimator->GetClipDuration(playerCharacter.Clip(name))>0; };
	const bool crawlPassage = traversal->GetLink() && traversal->GetLink()->kind == TraversalKind::Crawl;
	// 미끼(오리·라디오)는 머리 위에 얹고 다닌다. 통로를 기어갈 때는 들고 있는 물건이 무엇이든 머리에 얹는다.
	const bool crawlCarry=crawlPassage||mode==PlayerMode::Crawling;
	const bool headCarry=inventory->Get(1)>0&&(crawlCarry||HeldItemOnHead());
	const auto updateCarryAnchor=[&]{if(!playerHandAnchor)return;Vector3 anchor;Matrix4x4 inv;const bool head=headCarry;const auto& node=head?playerCharacter.headAnchorNode:playerCharacter.anchorNode;bool found=!node.empty()&&playerAnimator->TryGetNodeWorldPosition(node,anchor);if(head&&!found){anchor=player->GetPosition()+Vector3{0,config.playerHeight,0};found=true;}else if(head&&!crawlCarry){anchor.y+=playerCharacter.headCarryOffset;}if(found&&playerObject->GetComponent<TransformComponent>()->GetWorldMatrix().GetAffineInverse(inv))playerHandAnchor->GetComponent<TransformComponent>()->SetPosition(inv.TransformPoint(anchor));};
	// 대본이 튼 컷신이 플레이어를 움직이는 동안 자세는 컷신이 정한다. 들고 있는 물건만 손 위치에 맞춘다.
	if (sequenceDrivesPlayer) { updateCarryAnchor(); return; }
	// v5 7.3: standing still with Stitch within ScaredIdleRadius (horizontal, same
	// floor) plays Idle_Scared. It is a distance rule, not a heart-rate one.
	bool scared = false;
	if (brain && aiEnabled && monsterPlaced)
	{
		const Vector3 a = brain->GetPosition(), b = player->GetPosition();
		const float dx = a.x - b.x, dz = a.z - b.z;
		scared = config.FloorAt(a.y) == config.FloorAt(b.y) && dx * dx + dz * dz <= config.scaredIdleRadius * config.scaredIdleRadius;
	}
	// v5 7.1·7.3: Walk under WalkToRunSpeed, Run (jog role) up to RunToSprintSpeed,
	// Sprint (run role, arms up) from there. The thresholds are GameRules data.
	const std::string_view tier = speed >= config.runToSprintSpeed ? "run" : speed >= config.walkToRunSpeed && has("jog") ? "jog" : "walk";
	std::string_view role = speed < 15.0f ? (scared && has("scared") ? "scared" : "idle") : tier;
	// One clip per foot (Walk_L/R, Run_L/R, Sprint_L/R): each accepted step plays
	// that foot's clip once. S (P1) is the left foot, '.' (P2) the right one.
	std::string footRole;
	if (role == tier && !freeMove && player->GetLastFoot() >= 0)
	{
		footRole = std::string(tier) + (player->GetLastFoot() == 0 ? "L" : "R");
		if (has(footRole)) { role = footRole; }
	}
	bool loop = true;
	// v5 7.2·7.3: hiding and passages start with Crawl_Enter; leaving a passage
	// plays Crawl_Exit. A normal table exit is Crawl_Exit, a broken one Hide_PushOut.
	const bool lowPose = mode == PlayerMode::Hidden || mode == PlayerMode::Crawling || crawlPassage;
	if (lowPose && !wasLowPose && has("crawlEnter")) { crawlEnterRemaining = playerAnimator->GetClipDuration(playerCharacter.Clip("crawlEnter")); }
	if (!lowPose) { crawlEnterRemaining = 0.0f; }
	if (wasCrawlPassage && !crawlPassage && has("crawlExit")) { crawlExitRemaining = playerAnimator->GetClipDuration(playerCharacter.Clip("crawlExit")); }
	wasLowPose = lowPose;
	wasCrawlPassage = crawlPassage;
	if (mode == PlayerMode::Caught) { role = "caught"; loop = false; }
	else if (mode == PlayerMode::Hidden) { role = crawlEnterRemaining > 0.0f ? "crawlEnter" : "hide"; loop = role == "hide"; }
	else if (mode == PlayerMode::Exiting)
	{
		role = exitPushOut || !has("crawlExit") ? (has("hideExit") ? "hideExit" : "hide") : "crawlExit";
		loop = role == "hide";
	}
	else if (mode == PlayerMode::Hanging) { role = "hang"; }
	else if (mode == PlayerMode::Ladder) { role = "ladder"; }
	else if (mode == PlayerMode::Crawling || crawlPassage) { role = crawlEnterRemaining > 0.0f ? "crawlEnter" : "crawl"; loop = role == "crawl"; }
	else if (crawlExitRemaining > 0.0f && speed < 15.0f) { role = "crawlExit"; loop = false; }
	else if (player->IsStumbling() || mode == PlayerMode::Fallen)
	{
		const bool right = player->IsStumbling() && footErrorTime[1] < footErrorTime[0];
		role = right && has("stumbleRight") ? "stumbleRight" : "stumble"; loop = false;
	}
	else if (playerActionRemaining > 0 && (has(playerActionKind)||has("interact"))) { role = has(playerActionKind)?playerActionKind:"interact"; loop = false; }
	// v5 4.14: on the start screen the doll sits (Wake_Sit) until Start.
	else if ((StartScreenOpen() || respawnWaiting) && has("wakeSit")) { role = "wakeSit"; loop = true; }
	else if (playerWakeRemaining > 0 && speed < 15.0f && has("wake")) { role = "wake"; loop = false; }
	if(inventory->Get(1)>0&&playerActionRemaining<=0&&!lowPose&&mode==PlayerMode::Moving){if(role=="idle"&&has("carryIdle"))role="carryIdle";else if(role.starts_with("walk")&&has("carryWalk"))role="carryWalk";else if((role.starts_with("run")||role.starts_with("jog"))&&has("carryRun"))role="carryRun";}
	playerActionRemaining = (std::max)(0.0f, playerActionRemaining - deltaTime);
	crawlEnterRemaining = (std::max)(0.0f, crawlEnterRemaining - deltaTime);
	crawlExitRemaining = speed < 15.0f ? (std::max)(0.0f, crawlExitRemaining - deltaTime) : 0.0f;
	playerWakeRemaining = speed < 15.0f ? (std::max)(0.0f, playerWakeRemaining - deltaTime) : 0.0f;
	if (!has(role)) { role = "idle"; loop = true; }
	// 미끼를 머리 위에 얹고 다닐 때: 두 팔만 carryArms(Sprint) 클립의 머리 위로 든 자세로 고정하고,
	// 하체·몸통은 위에서 고른 평소 대기/걷기/달리기 동작을 그대로 쓴다.
	// 숨기·기어가기·잡힘·줍기 같은 다른 동작 중에는 팔 레이어를 끈다.
	const bool carryArms = headCarry && has("carryArms") && !lowPose && mode == PlayerMode::Moving && playerActionRemaining <= 0
		&& role != "crawlExit" && role != "wake" && role != "wakeSit";
	if (carryArms)
	{
		const bool fresh = playerAnimator->GetLayerClipName() != playerCharacter.Clip("carryArms");
		playerAnimator->PlayMaskedLayer(playerCharacter.Clip("carryArms"), {"clavicle_l", "clavicle_r"}, 0.2f, true, 0.0f);
		if (fresh) { playerAnimator->SetLayerTime(playerCharacter.carryArmsTime); }
	}
	else if (!playerAnimator->GetLayerClipName().empty()) { playerAnimator->StopLayer(0.2f); }
	playerAnimator->SetRootMotionInPlace(role=="hideExit" && exitPushOut);
	const auto isFootClip = [](std::string_view r) { return r.size() >= 2 && (r.back() == 'L' || r.back() == 'R') && (r.starts_with("walk") || r.starts_with("jog") || r.starts_with("run")); };
	const bool footClip = isFootClip(role);
	const bool locomotion = role == "walk" || role == "jog" || role == "run" || role=="carryWalk" || role=="carryRun";
	const bool previousLocomotion = playerAnimationRole == "walk" || playerAnimationRole == "jog" || playerAnimationRole == "run" || playerAnimationRole=="carryWalk" || playerAnimationRole=="carryRun";
	// 걸음 표시: 발 입력 한 번 = 그 발의 한 걸음. 새 걸음이 들어왔는지 먼저 센다.
	const int steps = player->GetStepCount();
	sinceStride += deltaTime;
	bool newStep = false;
	float stepInterval = config.stepMoveTime;
	if (steps != presentedStepCount)
	{
		const int added = steps - presentedStepCount;
		presentedStepCount = steps;
		if (added > 0)
		{
			newStep = true;
			stepInterval = std::clamp(sinceStride, config.fastInterval, (std::max)(config.fastInterval, config.stepMoveTime));
			pendingStrides = (std::min)(2, pendingStrides + added);
			const float halfCycle = 0.5f * playerAnimator->GetClipDuration(playerCharacter.Clip("walk"));
			strideRate = halfCycle > 0.0f ? std::clamp(halfCycle / stepInterval, 0.5f, 3.5f) : 1.0f;
			sinceStride = 0.0f;
		}
	}
	if (footClip)
	{
		// v5 7.3: the step clip plays once per accepted step and holds its last
		// pose until the next one. Its speed fits the step rhythm so the foot
		// lands with the input; the tier (Walk/Run/Sprint) is the clip itself,
		// never a sped-up Run.
		const bool restartStep = newStep || !isFootClip(playerAnimationRole);
		if (restartStep)
		{
			const float duration = playerAnimator->GetClipDuration(playerCharacter.Clip(role));
			footClipRate = duration > 0.0f ? std::clamp(duration / stepInterval, 0.6f, 2.5f) : 1.0f;
		}
		playerActionRestart = false;
		playerAnimator->Play(playerCharacter.Clip(role), restartStep ? 0.06f : 0.15f, false, false, restartStep);
		playerAnimationRole = role;
		pendingStrides = 0;
		playerAnimator->Step(deltaTime, footClipRate);
		updateCarryAnchor();
		return;
	}
	// 새로 받아들인 상호작용은 같은 동작 중이어도 처음부터 다시 재생한다.
	const bool restart = !loop && (role != playerAnimationRole || playerActionRestart);
	playerActionRestart = false;
	// v5 7.3: Crawl_Enter blends into Hide_Idle over 0.2 s.
	const float blend = role == "hide" && playerAnimationRole == "crawlEnter" ? 0.2f : 0.15f;
	playerAnimator->Play(playerCharacter.Clip(role), blend, loop, locomotion && previousLocomotion, restart);
	if (locomotion && !previousLocomotion && player->GetLastFoot() >= 0)
		playerAnimator->SetCyclePosition(player->GetLastFoot() == 0 ? 0.0f : 0.5f);
	if (!locomotion && sinceStride > 0.5f) { pendingStrides = 0; }
	playerAnimationRole = role;
	// 기어가기 통로 안에서는 실제로 움직일 때만 크롤 동작을 진행하고, 멈추면 현재 포즈로 멈춘다.
	float playbackRate = role == "crawl" && speed < 5.0f ? 0.0f : 1.0f;

	const float clipDuration = playerAnimator->GetCurrentClipDuration();
	if (locomotion && clipDuration > 0.0f && !freeMove && !player->IsStumbling())
	{
		playbackRate = 0.0f;
		if (pendingStrides > 0 && deltaTime > 0.0f)
		{
			// 다음 반주기 경계(발이 땅에 닿는 위치)까지만 재생하고 그 자세로 멈춘다.
			const float cycle = playerAnimator->GetCyclePosition();
			const float boundary = std::floor(cycle * 2.0f + 0.001f) * 0.5f + 0.5f;
			const float remaining = (boundary - cycle) * clipDuration;
			float advance = deltaTime * strideRate * (pendingStrides > 1 ? 1.5f : 1.0f);
			if (advance >= remaining) { advance = remaining; --pendingStrides; }
			playbackRate = advance / deltaTime;
		}
	}
	playerAnimator->Step(deltaTime, playbackRate);
	updateCarryAnchor();
}

bool BabyDollApplication::BuildMonster(std::string_view role)
{
	stitchFurShown.reset();
	// Characters.json에 stitch가 있으면 Art 프리팹으로 겉모습을 만들고, 없으면 옛 Scissorman 모델을 쓴다.
	const bool art = stitchCharacter.IsCustom();
	if (!art)
	{
		monsterModel = AssetManager::Get().LoadModel("Game/Content/BabyDoll/Scissorman/Scissorman.gltf");
		if (!monsterModel) { return false; }
	}
	// Stitch and its lights are placed in the map (GameRigComponent). They are
	// built here only when a map has not placed them yet; authored values win.
	bool created = false, attached = false;
	monsterObject = GameRig::FindOrCreate(*world, role, "SCISSORMAN", created);
	if (!monsterObject) { return false; }
	brain = Attach<StitchBrainComponent>(*monsterObject);
	// Stitch's red lights are gone (no light, no setting). Maps made before still
	// place the two rig objects ("stitchFrontLight", "stitchFill"): their lights
	// stay off (Level_Main has a pair per floor).
	for (const auto& object : world->GetGameObjects())
		if (const auto* rig = object->GetComponent<GameRigComponent>(); rig && (rig->role == "stitchFrontLight" || rig->role == "stitchFill"))
		{
			if (auto* spot = object->GetComponent<SpotLightComponent>()) { spot->SetEnabled(false); }
			if (auto* point = object->GetComponent<PointLightComponent>()) { point->SetEnabled(false); }
		}
	if (art)
	{
		monsterVisual = PlaceCharacterArt(*monsterObject, "Stitch art", stitchCharacter, "Stitch", stitchArtMaterials);
		if (!monsterVisual) { return false; }
		monsterModel = GameRig::FindInSubtree<AnimationComponent>(monsterVisual)->GetModel();
	}
	else
	{
		monsterVisual = GameRig::FindPart(monsterObject, "ScissormanVisual");
		if (monsterVisual)
		{
			// 맵/프리팹에 저장된 외형이 Scissorman 모델이 아니면 Scissorman으로 바꾼다.
			const AnimationComponent* placed = monsterVisual->GetComponent<AnimationComponent>();
			if (!placed || !placed->GetModel() || placed->GetModel()->GetPath() != monsterModel->GetPath())
			{
				monsterVisual->SetName("ScissormanVisual (replaced)");
				(void)monsterVisual->SetParent(nullptr);
				world->DestroyGameObject(monsterVisual);
				monsterVisual = nullptr;
			}
		}
		if (!monsterVisual)
		{
			monsterVisual = InstantiateModel(*world, monsterModel, {}, { std::string("ScissormanVisual"), Transform{} });
			if (!monsterVisual || !monsterVisual->SetParent(monsterObject)) { return false; }
		}
	}
	// monsterVisual은 크기와 바닥을 맞추는 겉모습 루트이고, 애니메이션은 그 아래(또는 루트) 모델 객체가 맡는다.
	AnimationComponent* animation = GameRig::FindInSubtree<AnimationComponent>(monsterVisual);
	if (!animation) { return false; }
	animator = Attach<PoseAnimatorComponent>(*animation->GetGameObject());
	const auto idle = stitchCharacter.IsCustom() ? stitchCharacter.Clip("idle") : std::string_view("Scissorman_Idle");
	if (!animator->Initialize(monsterModel, *animation) || !animator->Play(idle, 0.0f)) { return false; }
	inspectClip = 0;
	for (std::size_t index = 0; index < monsterModel->animations.size(); ++index)
	{
		if (monsterModel->animations[index]->GetName() == idle) { inspectClip = static_cast<int>(index); }
	}
	const auto [minimum, maximum] = CharacterBounds(*monsterModel);
	if (maximum.y - minimum.y < 0.001f) { return false; }
	if (art)
	{
		// 크기와 놓는 위치는 Stitch_Art 안 모델 객체의 Transform이 정한다. 키는 모델 원본 높이에 Art 루트까지의 크기를 곱한 값이다.
		monsterScale = 1.0f;
		float artScale = 1.0f;
		for (GameObject* object = animation->GetGameObject(); object && object != monsterVisual; object = object->GetParent())
			artScale *= object->GetComponent<TransformComponent>()->GetScale().y;
		monsterHeight = (maximum.y - minimum.y) * artScale;
		LogCharacter(stitchCharacter, "Stitch");
		return true;
	}
	// Characters.json에 stitch가 없을 때의 옛 Scissorman 모델: Art가 없으므로 키 296cm로 맞추고 바닥과 가운데를 맞춘다.
	monsterHeight = 296.0f;
	monsterScale = 296.0f / (maximum.y - minimum.y);
	const float floorOffset = -minimum.y * monsterScale;
	monsterVisual->GetComponent<TransformComponent>()->SetScale({ monsterScale, monsterScale, monsterScale });
	monsterVisual->GetComponent<TransformComponent>()->SetPosition({ -(minimum.x + maximum.x) * 0.5f * monsterScale, floorOffset, -(minimum.z + maximum.z) * 0.5f * monsterScale });
	// 원본 메시 경계 대신 실제 Idle 스킨 포즈의 최저점을 바닥에 맞춘다.
	animator->Step(0.0f);
	float posedMinimumY = 1e9f;
	std::vector<GameObject*> pendingObjects{ monsterVisual };
	for (std::size_t index = 0; index < pendingObjects.size(); ++index)
	{
		GameObject* object = pendingObjects[index];
		pendingObjects.insert(pendingObjects.end(), object->GetChildren().begin(), object->GetChildren().end());
		const SkinComponent* skin = object->GetComponent<SkinComponent>();
		const StaticMeshComponent* meshComponent = object->GetComponent<StaticMeshComponent>();
		std::vector<Matrix4x4> bones;
		Matrix4x4 meshModelInverse;
		if (!skin || !meshComponent || !meshComponent->GetStaticMesh()
			|| !skin->CalculateMeshModelInverse(meshModelInverse) || !skin->CalculateBoneMatrices(meshModelInverse, bones)) { continue; }
		const StaticMesh& mesh = *meshComponent->GetStaticMesh();
		if (mesh.skinWeights.size() != mesh.vertices.size()) { continue; }
		const Matrix4x4 matrix = object->GetComponent<TransformComponent>()->GetWorldMatrix();
		for (std::size_t vertex = 0; vertex < mesh.vertices.size(); ++vertex)
		{
			Vector3 skinned;
			const SkinWeights& weights = mesh.skinWeights[vertex];
			for (std::size_t influence = 0; influence < 4; ++influence)
			{
				if (weights.weights[influence] > 0.0f) { skinned += ModelPoint(mesh.vertices[vertex].position, bones[weights.joints[influence]]) * weights.weights[influence]; }
			}
			posedMinimumY = (std::min)(posedMinimumY, ModelPoint(skinned, matrix).y);
		}
	}
	if (posedMinimumY < 1e8f)
	{
		TransformComponent* visualTransform = monsterVisual->GetComponent<TransformComponent>();
		Vector3 offset = visualTransform->GetPosition();
		offset.y -= posedMinimumY;
		visualTransform->SetPosition(offset);
	}
	return true;
}

bool BabyDollApplication::Initialize()
{
	if (!RegisterPrototypeLightType()) { return false; }
	if (!LoadPrototypeConfig(config)) { Log::Write(LogLevel::Error, "BabyDoll", "Invalid or missing Prototype.json"); return false; }
	if (!contentScene || !world.IsBorrowed()) { Log::Write(LogLevel::Error, "MapPrototype", "An editor-owned Play World and map placements are required"); return false; }
	// 설정 메뉴가 전체 볼륨을 바꾸므로 종료할 때 되돌릴 값을 먼저 기억한다. World의 AudioSystem은 엔진 전체의 것이다.
	if (const AudioSystem* worldAudio = world->GetAudioSystem()) { masterVolumeBeforePlay = worldAudio->GetMasterVolume(); }
	// 게임 소리는 엔진이 이 World에 연결한 AudioSystem과 묶음으로 낸다. 연결이 없으면 소리 없이 진행한다.
	if (AudioSystem* worldAudio = world->GetAudioSystem(); !worldAudio || !audio.Initialize(*worldAudio, world->GetSoundGroup()))
	{
		Log::Write(LogLevel::Warning, "BabyDoll", "Audio cues could not be loaded; continuing without SFX");
	}
	layout = {};
	if (!LoadCharacterContent()) { Log::Write(LogLevel::Error, "BabyDoll", "Invalid Characters.json"); return false; }
	visualYawOffset = stitchCharacter.IsCustom() ? stitchCharacter.yaw : config.monsterVisualYawOffset;
	boxModel = AssetManager::Get().LoadModel("Game/Content/BabyDoll/Geometry/Box.gltf");
	ringModel = AssetManager::Get().LoadModel("Game/Content/BabyDoll/Geometry/SoundRingSurface.gltf");
	if (!boxModel || !ringModel) { Log::Write(LogLevel::Error, "BabyDoll", "Geometry assets could not be loaded"); return false; }
	space.baseGroundEnabled = false;
	tables.clear();
	tableVisuals.clear();
	deletedTables.clear();
	doorEnabled = brassKeyEnabled = silverKeyEnabled = exitGoalEnabled = false;
	// 맵 조명은 맵에 배치한 조명이 그대로 결정한다. 게임은 환경광을 만들거나 세기를 덮어쓰지 않는다.
	stitchArtMaterials.clear();
	playerArtMaterials.clear();
	if (!BuildMonster()) { Log::Write(LogLevel::Error, "BabyDoll", "Monster construction failed"); return false; }
	bool created = false, attached = false;
	stitchVisualObject = GameRig::FindOrCreatePart(monsterObject, "Voxel Stitches visual", created);
	if(!stitchVisualObject) {return false;}
	stitchVisual = Attach<StitchVisualComponent>(*stitchVisualObject);
	if(!stitchVisual->Initialize(boxModel)) {return false;}
	// Player, its camera and the hearing object are placed actors (GameRigComponent).
	placedPlayerCount = 0;
	for (const auto& object : world->GetGameObjects())
		if (const auto* rig = object->GetComponent<GameRigComponent>(); rig && rig->role == "player" && !object->IsPendingDestroy()) { ++placedPlayerCount; }
	playerObject = GameRig::FindOrCreate(*world, "player", "Player", created);
	// A dropped-in Player prefab starts where it was placed unless a Player Start overrides it.
	if (playerObject && !created) { placedPlayerPose = playerObject->GetComponent<TransformComponent>()->GetWorldTransform(); }
	else { placedPlayerPose.reset(); }
	GameObject* cameraObject = GameRig::FindOrCreate(*world, "camera", "Prototype camera", created);
	const bool cameraCreated = created;
	GameObject* soundObject = GameRig::FindOrCreate(*world, "hearing", "Gameplay hearing", created);
	if (!playerObject || !cameraObject || !soundObject) { return false; }
	// 소리를 듣는 귀다. 루트 객체로 두어 매 프레임 넣는 위치와 회전이 곧 월드 값이 되게 한다.
	GameObject* listenerObject = GameRig::FindOrCreate(*world, "listener", "Audio listener", created);
	if (!listenerObject) { return false; }
	GameRig::Ensure<AudioListenerComponent>(*listenerObject, attached);
	listenerTransform = listenerObject->GetComponent<TransformComponent>();
	if (!listenerTransform) { return false; }
	GameObject* playerFillObject = GameRig::FindOrCreatePart(playerObject, "Player local fill", created);
	if (!playerFillObject) { return false; }
	// A map without a placed Player prefab gets this light from code: chest height above the feet.
	if (created) { playerFillObject->GetComponent<TransformComponent>()->SetPosition({ 0.0f, 138.0f, 0.0f }); }
	playerFillLight = GameRig::Ensure<PointLightComponent>(*playerFillObject, attached);
	if (created || attached)
	{
		playerFillLight->SetColor({0.82f, 0.89f, 1.0f});
		playerFillLight->SetIntensity(0.16f);
		playerFillLight->SetRange(180.0f);
	}
	if (auto* fillTransform = playerFillObject->GetComponent<TransformComponent>())
	{
		playerFill.position = playerFill.appliedPosition = fillTransform->GetPosition();
		playerFill.range = playerFill.appliedRange = playerFillLight->GetRange();
		playerFill.enabled = playerFill.appliedEnabled = playerFillLight->IsEnabled();
	}
	player = Attach<PlayerMoveComponent>(*playerObject);
	traversal = Attach<TraversalComponent>(*playerObject);
	inventory = Attach<HandInventoryComponent>(*playerObject);
	objectSounds = Attach<ObjectSoundComponent>(*soundObject);
	if (!objectSounds->Load()) { return false; }
	heart = Attach<HeartComponent>(*playerObject);
	rearView = Attach<RearCameraComponent>(*playerObject);
	hearing = Attach<HearingComponent>(*soundObject);
	camera = GameRig::Ensure<CameraComponent>(*cameraObject, attached);
	if (cameraCreated || attached) { camera->SetClipDistances(5.0f, 10000.0f); }
	orbit = Attach<OrbitCameraComponent>(*cameraObject);
	orbit->SetCeiling(&cameraCeiling);
	caughtCamera = Attach<CaughtCameraComponent>(*cameraObject);
	caughtLight = GameRig::Ensure<PointLightComponent>(*cameraObject, attached);
	if (cameraCreated || attached)
	{
		caughtLight->SetRange(400.0f);
		caughtLight->SetColor({ 1.0f, 0.65f, 0.52f });
		caughtLight->SetIntensity(0.0f);
	}
	if (!world->SetDefaultCamera(camera)) { Log::Write(LogLevel::Error, "BabyDoll", "Active camera registration failed"); return false; }
	// "Player visual" in the Player prefab; older placed players named it "Voxel teddy visual".
	playerVisual = GameRig::FindPart(playerObject, "Player visual");
	if (!playerVisual) { playerVisual = GameRig::FindOrCreatePart(playerObject, "Voxel teddy visual", created); }
	if (!playerVisual) { return false; }
	if (playerCharacter.IsCustom())
	{
		if (!BuildPlayerCharacter()) { Log::Write(LogLevel::Error, "BabyDoll", "Authored player construction failed"); return false; }
	}
	else
	{
		doll = Attach<VoxelDollComponent>(*playerVisual);
		if (!doll->Initialize()) { Log::Write(LogLevel::Error, "BabyDoll", "Voxel teddy assets could not be loaded"); return false; }
	}
	// Held key props are saved parts of the player (may sit under a hand after a bake).
	carriedKeyVisual = GameRig::FindPart(playerObject, "Carried brass key");
	if (!carriedKeyVisual)
	{
		carriedKeyVisual = world->CreateGameObject("Carried brass key",{});
		if (!carriedKeyVisual||!carriedKeyVisual->SetParent(playerVisual)) { return false; }
		RigBox("Held brass shaft",{0.0f,0.0f,0.0f},{8.0f,35.0f,8.0f},"Game/Content/BabyDoll/Materials/Rig/BrassKey.material.json",carriedKeyVisual);
		RigBox("Held brass head",{0.0f,24.0f,0.0f},{25.0f,20.0f,8.0f},"Game/Content/BabyDoll/Materials/Rig/BrassKey.material.json",carriedKeyVisual);
	}
	secondCarriedKey = GameRig::FindPart(playerObject, "Carried silver key");
	if (!secondCarriedKey)
	{
		secondCarriedKey = world->CreateGameObject("Carried silver key",{});
		if(!secondCarriedKey||!secondCarriedKey->SetParent(playerVisual)) {return false;}
		RigBox("Held silver shaft",{0.0f,0.0f,0.0f},{8.0f,35.0f,8.0f},"Game/Content/BabyDoll/Materials/Rig/SilverKey.material.json",secondCarriedKey);
		RigBox("Held silver head",{0.0f,24.0f,0.0f},{25.0f,20.0f,8.0f},"Game/Content/BabyDoll/Materials/Rig/SilverKey.material.json",secondCarriedKey);
	}
	const std::vector<ObjectID> beforeChapter=SnapshotObjects(*world);
	collectingContent = true;
	if (!secondCarriedKey) { return false; }
	collectingContent = false;
	RegisterContentObjects(beforeChapter);
	const auto ringMaterial = AssetManager::Get().LoadMaterial("Game/Content/BabyDoll/Materials/SoundRing.material.json");
	if (!ringMaterial) { return false; }
	soundRing = GameRig::Find(*world, "soundRing");
	if (!soundRing)
	{
		soundRing = InstantiateModel(*world, ringModel, { ringMaterial }, { std::string("Sound radius"), Transform{} });
		if (!soundRing) { return false; }
		auto rig = std::make_unique<GameRigComponent>(); rig->role = "soundRing"; soundRing->AddComponent(std::move(rig));
	}
	if (!soundRing || ringModel->meshes.empty()) { return false; }
	// 맵의 표시 설정을 Play 복사본에만 적용한다. 편집 원본의 재질은 바꾸지 않는다.
	// 왼발(파란 발)과 오른발(빨간 발) 두 가지 재질을 만들어 두고 걸음마다 바꾼다.
	// 색만 다르고 셰이더(안쪽으로 갈수록 희미해지는 띠)는 같다.
	MaterialParameters ringParameters = ringMaterial->parameters;
	MaterialParameters rightRingParameters = ringMaterial->parameters;
	rightRingParameters.baseColor = SoundRingAppearanceComponent{}.rightColor;
	if (const auto* appearance = soundRing->GetComponent<SoundRingAppearanceComponent>())
	{
		ringParameters.baseColor = appearance->color;
		ringParameters.baseColorAlpha = appearance->opacity;
		rightRingParameters.baseColor = appearance->rightColor;
		rightRingParameters.baseColorAlpha = appearance->opacity;
	}
	const auto ringInstance = std::make_shared<const Material>("Sound ring appearance (left foot)", "", std::move(ringParameters));
	soundRingMaterials = {ringInstance, std::make_shared<const Material>("Sound ring appearance (right foot)", "", std::move(rightRingParameters))};
	soundRingFoot = 0;
	std::vector<GameObject*> ringParts{ soundRing };
	while (!ringParts.empty())
	{
		GameObject* part = ringParts.back();
		ringParts.pop_back();
		if (auto* mesh = part->GetComponent<StaticMeshComponent>())
		{
			mesh->SetStaticMesh(ringModel->meshes.front());
			if (!mesh->SetMaterial(0, ringInstance)) { return false; }
		}
		const auto& children = part->GetChildren();
		ringParts.insert(ringParts.end(), children.begin(), children.end());
	}
	{
		// 사물 소리 링: 발소리 링과 같은 띠 셰이더에 노란색(SoundRingAppearanceComponent.objectColor).
		MaterialParameters objectParameters = ringMaterial->parameters;
		objectParameters.baseColor = SoundRingAppearanceComponent{}.objectColor;
		objectParameters.baseColorAlpha = SoundRingAppearanceComponent{}.objectOpacity;
		if (const auto* appearance = soundRing->GetComponent<SoundRingAppearanceComponent>())
		{
			objectParameters.baseColor = appearance->objectColor;
			objectParameters.baseColorAlpha = appearance->objectOpacity;
		}
		objectRings = std::make_unique<ObjectSoundRings>();
		if (!objectRings->Initialize(*world, ringModel, std::make_shared<const Material>("Object sound ring", "", std::move(objectParameters))))
		{
			Log::Write(LogLevel::Warning, "BabyDoll", "Object sound ring quad is missing; glass and lure sounds show no ring");
			objectRings.reset();
		}
	}
	lurePathPreview = std::make_unique<LurePathPreview>();
	if (!lurePathPreview->Initialize(*world, ringModel))
	{
		Log::Write(LogLevel::Warning, "BabyDoll", "Lure path preview materials are missing; the held lure shows no path");
		lurePathPreview.reset();
	}
	const std::vector<ObjectID> beforeProps=SnapshotObjects(*world);
	RegisterContentObjects(beforeProps);
	checkpointWriter = std::make_unique<CheckpointWriter>();
	devCheckpointWriter = std::make_unique<CheckpointWriter>();
	InitializeContentScene();
	if (!ApplyContentScene()) { Log::Write(LogLevel::Error, "MapPrototype", contentScene->status); return false; }
	BuildScenarioVisualItems();
	CollectAuthoredSounds();
	ResetRun(false);
	if (!InitializeScenario()) { return false; }
	physicsHealthy = world->GetPhysicsScene().Update(0.0f);
	if (!physicsHealthy) { Log::Write(LogLevel::Error, "BabyDoll", "Physics scene preparation failed"); return false; }
	inspect = false;
	paused = true;
	runUntouched = true;
	Present(1.0f);
	// 엔진이 다음 맵을 열지 못하면 이 맵에 남는다. 덮던 화면을 거두고 다시 시도할 수 있게 한다.
	openLevelFailedSubscription = world->SubscribeOpenLevelFailed([this](const LevelOpenRequest&)
		{
			levelOpenRequested = false;
			levelTransition = {};
			toast = "다음 층을 열지 못했다";
			toastTime = 5.0f;
		});
	Log::Write(LogLevel::Info, "BabyDoll", "Ready: S/Period cooperative input, rear CCTV, proximity lamps, Jolt props");
	return soundRing != nullptr;
}

void BabyDollApplication::SetCaptured(bool newCaptured)
{
	if (newCaptured) { scenarioEscMenu = false; }
	captured = newCaptured;
	justCaptured = newCaptured;
	if (world) { world->SetCursorMode(newCaptured ? CursorMode::Captured : CursorMode::Visible); }
	pending = {};
	accumulator = 0.0f;
}

void BabyDollApplication::ResetRun(bool clearSaved)
{
	SelectScenarioStitch(1);
	audio.Reset();
	audioObstructionTimer = 0.0f;
	monsterAudioOccluded = false;
	chaseViewWeight = 0.0f;
	if (clearSaved) { ClearCheckpointFile(); }
	progress = {};
	inventory->Restore({});
	traversal->Reset(config.hangDuration);
	objectSounds->Reset();
	if (objectRings) { objectRings->Clear(); }
	wasOnGlass = false; glassTravel = glassRingRadius = 0.0f;
	if (exitDoor) { exitDoor->Restore({}); }
	deaths = 0;
	clearTime = 0.0f;
	endingBlackout = endingBlackoutSeconds = 0.0f;
	soundPulseTime = 0.0f;
	footErrorTime = {};
	player->Reset(playerStart);
	player->SetYaw(playerStartYaw);
	heart->Reset(config);
	brain->Reset(monsterStart);
	stitchVisual->Reset();
	rearView->Clear();
	physicsProps.Reset(*world);
	physicsProps.SyncSpace(*world, space);
	for (std::size_t k=0;k<lamps.size();++k) { if(k>=deletedLamps.size()||!deletedLamps[k])lamps[k]->Reset(); }
	previousPlayerPosition = playerStart;
	previousPlayerYaw = player->GetYaw();
	if (doll) { doll->Reset(playerStart); }
	playerActionRemaining = playerActionLockRemaining = 0; catchGraceRemaining = 0; playerActionKind="interact"; doorCooldownRemaining = 0; doorCooldownIndex = -1;
	playerWakeRemaining = playerAnimator && playerCharacter.clips.contains("wake") ? playerAnimator->GetClipDuration(playerCharacter.Clip("wake")) : 0.0f; wakeLockRemaining = playerWakeRemaining; respawnWaiting = false;
	previousMonsterPosition = monsterStart;
	previousMonsterYaw = brain->GetYaw();
	monsterAnimationSpeed = 0.0f;
	monsterLocomoting = false;
	// 컷신이 Stitch를 움직이고 있었으면 여기서 놓는다. 아래 Stitch 위치는 재시작, 복원 값이다.
	if (levelScenario) { StopScenarioSequence(); }
	creatureAnimation.Reset();
	if (animator) { animator->StopLayer(0.0f); }
	for (HideTableComponent* table : tables) { table->Restore({table->initialUses,false}); }
	ResetContentGameplay();
	occupiedTable = -1;
	gameTime = caughtTime = exitTime = accumulator = soundRadius = footRadius = 0.0f;
	pending = {};
	ApplyTableVisuals();
	if (const auto* view = playerObject ? playerObject->GetComponent<ThirdPersonCameraComponent>() : nullptr) { view->Apply(config); }
	orbit->Reset(playerStart + Vector3{ 0.0f, config.cameraAimHeight, 0.0f }, playerStartYaw, config);
	checkpoint = { playerStart, monsterStart, {}, true };
	for(const HideTableComponent* table:tables)checkpoint.tables.push_back(table->Capture());
	checkpoint.facingYaw=playerStartYaw;
	if(contentScene) { contentScene->activatedCheckpoints.clear(); }
	checkpoint.progress = progress;
	checkpoint.hands = inventory->Capture();
	if (exitDoor) { checkpoint.door = exitDoor->state; }
	checkpoint.gameplay=CaptureContentGameplay();
	checkpoint.monster = brain->Capture();
	checkpoint.props = physicsProps.Capture(*world);
	checkpoint.heart = heart->Capture();
	checkpoint.soundSequence = hearing->GetSequence();
	ApplyProgressVisuals();
	toast.clear();
	toastTime = 0.0f;
	resetRequested = false;
	if(levelScenario)InitializeScenario();
}

void BabyDollApplication::ApplyProgressVisuals()
{
	if (exitDoor)
	{
		space.obstacles[doorObstacle].enabled = doorEnabled && !exitDoor->IsPassable();
		doorVisual->GetComponent<TransformComponent>()->SetPosition(layout.doorPosition + Vector3{0.0f, 215.0f + exitDoor->state.opening * 650.0f, 0.0f});
	}
	const float visible = !brassKeyEnabled || progress.HasKey() ? 0.001f : 1.0f;
	if (keyVisual) { keyVisual->GetComponent<TransformComponent>()->SetScale({visible, visible, visible}); }
	const float carried = 0.001f;
	carriedKeyVisual->GetComponent<TransformComponent>()->SetScale({carried, carried, carried});
	const int brassHand = inventory->Get(0) == 1 ? 0 : 1;
	if(GameObject* hand=GetPlayerHandAnchor(brassHand)) {carriedKeyVisual->SetParent(hand);}
	carriedKeyVisual->GetComponent<TransformComponent>()->SetPosition({0.0f,-32.0f,12.0f});
	const bool silver = inventory->Get(0) == 2 || inventory->Get(1) == 2;
	if (secondKeyVisual) { secondKeyVisual->GetComponent<TransformComponent>()->SetScale(silver || !silverKeyEnabled ? Vector3{0.001f,0.001f,0.001f} : Vector3{1.0f,1.0f,1.0f}); }
	if (secondCarriedKey)
	{
		secondCarriedKey->GetComponent<TransformComponent>()->SetScale({0.001f,0.001f,0.001f});
		if(GameObject* hand=GetPlayerHandAnchor(inventory->Get(0)==2?0:1)) {secondCarriedKey->SetParent(hand);}
		secondCarriedKey->GetComponent<TransformComponent>()->SetPosition({0.0f,-32.0f,12.0f});
	}
}

void BabyDollApplication::RestoreCheckpoint()
{
	if (objectRings) { objectRings->Clear(); }
	wasOnGlass = false; glassTravel = glassRingRadius = 0.0f;
	// 체크포인트에서 다시 시작(사망·이어하기)할 때는 초반 조작 안내를 띄우지 않는다(UI 기획서 v2 9장).
	tutorialGuide.Stop();
	if (levelScenario && !checkpoint.scenarioState.empty()) {
		LevelScenario saved = *levelScenario;
		if (saved.Decode(checkpoint.scenarioState)) SelectScenarioStitch(saved.chapter);
	}
	audio.Reset();
	audioObstructionTimer = 0.0f;
	monsterAudioOccluded = false;
	chaseViewWeight = 0.0f;
	progress = checkpoint.progress;
	inventory->Restore(checkpoint.hands);
	if (exitDoor) { exitDoor->Restore(checkpoint.door); }
	RestoreContentGameplay(checkpoint.gameplay);
	traversal->Reset(config.hangDuration);
	objectSounds->Reset();
	player->Reset(checkpoint.playerPosition);
	player->SetYaw(checkpoint.facingYaw);
	player->RestoreFoot(checkpoint.playerLastFoot);
	// 진행도는 복원하지만 재시작 순간의 추격/심박은 새로 시작한다.
	heart->Reset(config);
	stitchVisual->Reset();
	rearView->Clear();
	hearing->RestoreSequence(checkpoint.soundSequence);
	physicsProps.Restore(*world,checkpoint.props);
	physicsProps.SyncSpace(*world, space);
	for (auto* lamp : lamps) { lamp->Reset(); }
	for (std::size_t index = 0; index < tables.size(); ++index) { tables[index]->Restore(checkpoint.tables[index]); }
	occupiedTable = -1;
	caughtTime = exitTime = soundPulseTime = 0.0f;
	footRadius = soundRadius = 0.0f;
	pending = {};
	previousPlayerPosition = checkpoint.playerPosition;
	previousPlayerYaw = player->GetYaw();
	if (doll) { doll->Reset(checkpoint.playerPosition); }
	playerActionRemaining = playerActionLockRemaining = 0; catchGraceRemaining = 0; playerActionKind="interact"; doorCooldownRemaining = 0; doorCooldownIndex = -1;
	playerWakeRemaining = playerAnimator && playerCharacter.clips.contains("wake") ? playerAnimator->GetClipDuration(playerCharacter.Clip("wake")) : 0.0f; wakeLockRemaining = playerWakeRemaining;
	monsterAnimationSpeed = 0.0f;
	monsterLocomoting = false;
	// 컷신이 Stitch를 움직이고 있었으면 여기서 놓는다. 아래 Stitch 위치는 재시작, 복원 값이다.
	if (levelScenario) { StopScenarioSequence(); }
	creatureAnimation.Reset();
	if (animator) { animator->StopLayer(0.0f); }
	ApplyTableVisuals();
	ApplyProgressVisuals();
	// 체크포인트는 플레이어가 그곳에 도착한 순간 그대로다. 스티치도 저장할 때의 자리·상태·동작으로 되돌린다.
	// 죽은 순간의 스티치를 남기면 되돌린 문 앞에서 계속 부수거나, 다시 세운 장면과 어긋났다.
	if (levelScenario && !checkpoint.scenarioState.empty()) { brain->Restore(checkpoint.monster); }
	Vector3 monsterKept = brain->GetPosition();
	if(levelScenario&&!checkpoint.scenarioState.empty()){int sectionDeaths=levelScenario->sectionDeaths;levelScenario->Decode(checkpoint.scenarioState);endingBlackout=endingBlackoutSeconds=0;levelScenario->inside.clear()/* QA 1F-11: volumes the save was taken in (the glass) are judged again from real overlap, so stepping back on them fires */;levelScenario->sectionDeaths=sectionDeaths;levelScenario->assist=sectionDeaths>=int(levelScenario->Tune("assistDeaths",5));
		const Vector3 freed=FreeStrandedShutters(monsterKept);
		if(PrototypeMath::Distance(freed,monsterKept)>1){brain->Reset(freed);}
		// Level_Main continued from a B1F save starts on 1F patrol settings: switch them once (a death restart keeps the route index).
		if(levelScenario->chapter==2&&!genericContentMode&&SplitFloorsByHeight()&&config.patrolSpeed!=levelScenario->Tune("patrol2",160))ApplyBasementPatrol();
		if(levelScenario->chapter==2&&!genericContentMode)levelScenario->subtitle="다시 시작 · "+Lv02CheckpointLabel(); // LV02 checkpoint name
		// A checkpoint saved where Stitch caught the player (B1 master card) put
		// him right beside the respawn, still chasing: every restart was another
		// death. Restart him in patrol, away from the respawn when too close.
		// QA AI-04: the brain snapshot has no route; put him back on the one the checkpoint was saved with.
		if(!levelScenario->patrolRoute.empty()&&!levelScenario->Flag("smashloop:radio.target"))ApplyScenarioPatrolRoute(levelScenario->patrolRoute);
		// Saves made before the floor change ended 1F sequences carry a 1F route on B1F (EXHIBIT01_SMASH
		// finished downstairs: patrol|shop.west,shop.east). No point on his floor: use the B1F patrol.
		if(levelScenario->chapter==2&&!genericContentMode){const auto& r=brain->GetPatrolRoute(brain->GetPosition().y);if(std::none_of(r.begin(),r.end(),[&](const Vector3& p){return config.FloorAt(p.y)==config.FloorAt(brain->GetPosition().y);}))ApplyBasementPatrol();}
		// The comment above is the rule: a restart is a fresh patrol. The brain snapshot is the chase or search of
		// the moment the checkpoint was saved; left as it was he could search a goal he never reaches and never
		// patrol again. Scripted control (smash loop, knock, script, alarm) keeps its own state.
		if(levelScenario->visible&&CurrentStitchControl()==StitchControl::Brain&&!levelScenario->Flag("smashloop:radio.target")&&brain->GetState()!=StitchState::Patrol){levelScenario->flags["chase"]=false;brain->ChangeState(StitchState::Patrol);}
		monsterPlaced=levelScenario->visible;
		if(monsterPlaced){const Vector3 safe=SafeScenarioRestart(brain->GetPosition(),checkpoint.playerPosition);if(PrototypeMath::Distance(safe,brain->GetPosition())>1)brain->Reset(safe);}
		// "restart" triggers replay what the save was taken after (e.g. repair + knock the B1 doll-room door).
		const std::size_t restartRuns = levelScenario->runs.size();
		ScenarioEvent("restart");
		ApplyRestartPrelude(restartRuns);
		// 리스폰 대기 화면에서는 시나리오가 돌지 않는다. 문 부서짐 같은 조건 애니메이션을 지금 맞춰야
		// 되돌린 문이 부서진 모습으로 남은 채 스티치가 그 앞에서 두드리지 않는다.
		FollowScenarioProps();
		FollowLightStages();
		RefreshScenarioVisuals();}
	previousMonsterPosition = brain->GetPosition();
	previousMonsterYaw = brain->GetYaw();
	orbit->Reset(checkpoint.playerPosition + Vector3{0.0f, config.cameraAimHeight, 0.0f}, checkpoint.facingYaw, config);
	toast = "체크포인트에서 다시 시작했다";
	toastTime = 5.0f;
}

int BabyDollApplication::FindObjectiveInteraction() const
{
	if (!exitDoor) { return 0; }
	if(player->GetMode()!=PlayerMode::Moving) {return 0;}
	const int selected=FindEscapeInteraction(progress, layout, space, player->GetPosition(), player->GetMode(), orbit->GetYaw(), doorObstacle);
	if(selected==1 && brassKeyEnabled) {return 1;}
	if(!doorEnabled)return 0;
	const Vector3 position=player->GetPosition();
	const Vector3 nearest=layout.ClosestDoorPoint(position);
	const Vector3 delta=nearest-position;
	const float distance=PrototypeMath::Distance(position,nearest);
	if(std::abs(position.y-layout.doorPosition.y)>80.0f||distance>layout.interactionDistance) {return 0;}
	if(distance>30.0f&&(delta/distance).Dot(PrototypeMath::Direction(orbit->GetYaw()))<0.15f) {return 0;}
	if(distance>1.0f&&space.CameraDistance(position+Vector3{0.0f,65.0f,0.0f},delta/distance,distance,0.0f,doorObstacle)<distance-5.0f) {return 0;}
	return exitDoor->state.locked?3:exitDoor->state.targetOpen?4:2;
}

int BabyDollApplication::FindInteraction() const
{
	if (player->GetMode() != PlayerMode::Moving) { return -1; }
	float best = -2.0f;
	int selected = -1;
	const Vector3 forward = PrototypeMath::Direction(orbit->GetYaw());
	for (std::size_t index = 0; index < tables.size(); ++index)
	{
		if (deletedTables[index] || tables[index]->IsBroken()) { continue; }
		if (!tables[index]->AllowsEntryFrom(player->GetPosition())) { continue; }
		Vector3 toTable = (tables[index]->authored?tables[index]->interactionPosition:tables[index]->center) - player->GetPosition();
		const float distance = PrototypeMath::Length(toTable);
		if (distance > tables[index]->interactionRadius) { continue; }
		if(distance<0.001f){if(tables[index]->authored)return static_cast<int>(index);continue;}
		const float visibleDistance = space.CameraDistance(player->GetPosition() + Vector3{ 0.0f, 60.0f, 0.0f }, toTable / distance, distance, 0.0f,tables[index]->authored?std::optional<std::size_t>{tables[index]->obstacleIndex}:std::nullopt);
		if (visibleDistance < distance - 5.0f) { continue; }
		const float score = (toTable / distance).Dot(forward);
		if (score > 0.15f && score > best) { selected = static_cast<int>(index); best = score; }
	}
	return selected;
}

namespace
{
	// Creature 잡힘 구도: 얼굴과 펼친 촉수가 한 화면에 들어오도록 모델 키에 비례해 물러선다.
	// height는 Stitch 겉모습의 실제 키(cm, monsterHeight)다.
	float CreatureCaughtAimHeight(float height) { return height * 0.8f; }
	CaughtCameraFraming CreatureCaughtFraming(float height)
	{
		return CaughtCameraFraming{ height * 0.95f, height * 0.95f, 54.0f, 0.0f };
	}
}

void BabyDollApplication::BeginCaught()
{
	if (player->GetMode() == PlayerMode::Caught) { return; }
	caughtByHazard = false;
	// 점프스케어는 UI 없이 보여 준다. 발전기 같은 조작판이 열린 채 잡히면 조용히 닫는다
	// (readClose 이벤트는 보내지 않는다: 죽음이 체크포인트로 되돌린다).
	if (levelScenario && !levelScenario->readID.empty()) { levelScenario->readID.clear(); levelScenario->mini.mode.clear(); SetCaptured(true); }
	caughtCamera->Begin(brain->GetPosition(), player->GetPosition(), brain->GetYaw());
	const bool creature=StitchCreatureAnimation::Supports(stitchCharacter);
	if((useVoxelStitch && !stitchCharacter.IsCustom()) || creature)
	{
		// 촉수 바깥의 구도가 벽에 막히면 가까운 방향부터 빈 구도를 찾는다.
		const Vector3 origin=brain->GetPosition()+Vector3{0.0f,creature?CreatureCaughtAimHeight(monsterHeight):config.caughtTentacleAimHeight,0.0f};
		const float required=creature?CreatureCaughtFraming(monsterHeight).distance+18.0f:35.0f+config.caughtTentacleDistance+18.0f;
		const float initialYaw=caughtCamera->GetFacingYaw();
		float bestYaw=initialYaw, bestClearance=-1.0f;
		for(float offset:{0.0f,30.0f,-30.0f,60.0f,-60.0f,90.0f,-90.0f,135.0f,-135.0f,180.0f})
		{
			const float yaw=initialYaw+offset;
			const float clearance=space.CameraDistance(origin,PrototypeMath::Direction(yaw),required,12.0f);
			if(clearance>bestClearance) {bestClearance=clearance;bestYaw=yaw;}
			if(clearance>=required-0.01f) {break;}
		}
		caughtCamera->Begin(brain->GetPosition(),brain->GetPosition()+PrototypeMath::Direction(bestYaw)*100.0f,bestYaw);
		if(!creature) stitchVisual->RevealForCapture();
		caughtCamera->BlendFrom(*camera);
	}
	player->SetMode(PlayerMode::Caught);
	caughtTime = 0.0f;
	++deaths;
	if(levelScenario){++levelScenario->sectionDeaths;levelScenario->assist=levelScenario->sectionDeaths>=int(levelScenario->Tune("assistDeaths",5));}
	pending = {};
	rearView->Clear();
	toastTime = 0.0f;
	if (StitchCreatureAnimation::Supports(stitchCharacter)) { creatureAnimation.PlayCatch(*animator, stitchCharacter); creatureAnimationTarget = animator; }
	else animator->Play(stitchCharacter.IsCustom() ? stitchCharacter.Clip("catch") : "Scissorman_SimplesAttack", 0.06f, false, false, true);
}

void BabyDollApplication::BeginHazardDeath()
{
	// The belt shredder (design doc 2.3): the same death and checkpoint respawn
	// as being caught, but Stitch plays no part and the camera stays put.
	if (player->GetMode() == PlayerMode::Caught) { return; }
	caughtByHazard = true;
	player->SetMode(PlayerMode::Caught);
	caughtTime = 0.0f;
	++deaths;
	if(levelScenario){++levelScenario->sectionDeaths;levelScenario->assist=levelScenario->sectionDeaths>=int(levelScenario->Tune("assistDeaths",5));}
	pending = {};
	rearView->Clear();
	toastTime = 0.0f;
	StitchImpactShake(player->GetPosition(), 1.0f);
}

void BabyDollApplication::StitchImpactShake(const Vector3& at, float scale)
{
	if (!smashShakeEnabled) { return; } // settings: 내려치기 화면 흔들림 off
	// Felt fully within 4 m of the doll, fading out at smashShakeRange.
	const float distance = PrototypeMath::Distance(at, player->GetPosition());
	const float reach = std::clamp(1.0f - (distance - 400.0f) / (std::max)(1.0f, config.smashShakeRange - 400.0f), 0.0f, 1.0f);
	if (scale * reach <= 0.0f) { return; }
	impactShakeScale = impactShakeTime > 0.0f ? (std::max)(impactShakeScale, scale * reach) : scale * reach;
	impactShakeTime = config.smashShakeTime;
}

void BabyDollApplication::ApplyImpactShake(float deltaTime)
{
	if (impactShakeTime <= 0.0f || config.smashShakeTime <= 0.0f) { return; }
	// A thud: the view drops at once and dips forward, then settles in a few quick, fading bounces.
	const float age = config.smashShakeTime - impactShakeTime;
	const float fade = impactShakeTime / config.smashShakeTime;
	const float envelope = impactShakeScale * fade * fade;
	auto* transform = camera->GetGameObject()->GetComponent<TransformComponent>();
	const EulerAngles rotation = transform->GetRotation();
	const float yaw = rotation.yaw * 0.01745329252f;
	const Vector3 right{ std::cos(yaw), 0.0f, -std::sin(yaw) };
	const float bounce = std::cos(age * 52.0f);
	transform->SetPosition(transform->GetPosition() + Vector3{ 0.0f, -config.smashShakeStrength * envelope * bounce, 0.0f }
		+ right * (config.smashShakeStrength * 0.3f * envelope * std::sin(age * 71.0f)));
	transform->SetRotation({ rotation.pitch + config.smashShakeAngle * envelope * bounce,
		rotation.yaw + config.smashShakeAngle * 0.25f * envelope * std::sin(age * 63.0f),
		rotation.roll + config.smashShakeAngle * 0.5f * envelope * std::sin(age * 47.0f) });
	impactShakeTime = (std::max)(0.0f, impactShakeTime - deltaTime);
}

bool BabyDollApplication::IsOccupiedTableBeingSmashed() const
{
	// A door knock or scripted radio attack uses the same animation. It must
	// never lock an unrelated hiding prop, especially while that AI is paused.
	return occupiedTable >= 0 && tables[occupiedTable]->IsBreakableOccupancy()
		&& aiEnabled && (!levelScenario || (!levelScenario->scriptMonster && levelScenario->knockID.empty()
			&& std::none_of(levelScenario->lures.begin(), levelScenario->lures.end(), [](const auto& lure) { return lure.smash >= 0; })))
		&& brain->GetAction() == StitchAction::Smashing
		&& PrototypeMath::Distance(brain->GetPosition(), tables[occupiedTable]->center) <= config.hideSuspicionRadius;
}

void BabyDollApplication::Interact(int selected)
{
	if (player->GetMode() == PlayerMode::Hidden)
	{
		if (!IsOccupiedTableBeingSmashed()) { LeaveTable(false); }
		return;
	}
	const int index = selected >= 0 ? selected : FindInteraction();
	if (index < 0) { return; }
	if (!tables[index]->CanEnter(player->GetPosition(), space, config.playerRadius, config.playerHeight))
	{
		toast = "들어가는 길이나 출구가 막혀 있다. 다른 쪽을 살펴보자";
		toastTime = 3.f;
		return;
	}
	// v5 4.4·4.7: holding an item, T at a table drops it in front and hides at once.
	// A lure dropped this way does not start.
	if (levelScenario)
	{
		if (inventory->Get(1) > 0 && !DropScenarioItem(false, tables[index]))
		{
			toast = "아이템을 내려놓을 공간이 없다";
			toastTime = 2.0f;
			return;
		}
	}
	occupiedTable = index;
	hideEntryPosition = player->GetPosition();
	tables[index]->Enter(brain->GetState() == StitchState::Chase, player->GetPosition());
	// Face into the hiding place and turn the view the same way, so the hiding
	// camera starts behind the player, on the side they came in from.
	const Vector3 inward = tables[index]->center - hideEntryPosition;
	if (inward.x * inward.x + inward.z * inward.z > 1.0f)
	{
		const float inwardYaw = std::atan2(inward.x, inward.z) * 57.2957795f;
		player->SetYaw(inwardYaw);
		orbit->TurnTo(inwardYaw);
	}
	player->SetMode(PlayerMode::Hidden);
	player->Teleport(tables[index]->center);
	if(levelScenario)for(const auto& b:contentScene->gameplay)if(b.table==index){ScenarioEvent("hide",b.item.designID);break;}
	if (tables[index]->IsBreakableOccupancy()) { toast = "여기는 이미 한 번 숨었던 곳이다"; toastTime = 4.0f; }
}

bool BabyDollApplication::TableLeaveDestination(bool forced, Vector3& destination) const
{
	if (occupiedTable < 0) { return false; }
	float exitYaw = orbit->GetYaw();
	if (hiddenMoveForward * hiddenMoveForward + hiddenMoveRight * hiddenMoveRight > 0.04f)
		exitYaw += std::atan2(hiddenMoveRight, hiddenMoveForward) * 57.2957795f;
	if (!tables[occupiedTable]->FindExit(exitYaw, brain->GetPosition(), space, destination, forced, config.playerRadius, config.playerHeight)) { return false; }
	// 테이블이 부서지면 고른 출구 쪽으로 구르며(Hide_PushOut) 튀어나와 출구보다 더 멀리 간다.
	// 거리는 hidePushOutDistance(숨은 자리 기준, 출구보다 가까우면 출구까지)이고, 그 자리가
	// 막혀 있으면 출구 쪽으로 조금씩 당겨 비어 있는 곳을 쓴다. 다 막히면 출구 지점이다.
	if (forced && levelScenario)
	{
		const Vector3 exitStart = player->GetPosition();
		Vector3 toward{destination.x - exitStart.x, 0.0f, destination.z - exitStart.z};
		const float length = toward.Length();
		const float reach = (std::max)(length, levelScenario->Tune("hidePushOutDistance", 260.0f));
		for (float fraction : {1.0f, 0.75f, 0.5f, 0.25f})
		{
			const float distance = length + (reach - length) * fraction;
			Vector3 rolled = exitStart + toward / (std::max)(length, 0.001f) * distance;
			rolled.y = destination.y;
			if (length > 0.01f && space.IsFree(rolled, config.playerRadius, config.playerHeight)
				&& space.CanTraverse(destination, rolled, config.playerRadius, 75.0f)) { destination = rolled; break; }
		}
	}
	return true;
}

void BabyDollApplication::LeaveTable(bool forced)
{
	if (occupiedTable < 0) { return; }
	Vector3 destination;
	const bool found = TableLeaveDestination(forced, destination);
	hiddenMoveForward = hiddenMoveRight = 0.0f;
	if (!found)
	{
		if (forced)
		{
			// 모든 출구가 막혀도 부서진 테이블의 숨기 보호가 남지 않게 한다.
			tables[occupiedTable]->Leave();
			occupiedTable = -1;
			if (godMode) { player->SetMode(PlayerMode::Moving); return; } // 무적 모드: 잡히지 않고 그 자리에서 나온다.
			BeginCaught();
			return;
		}
		else
		{
		toast = "출구가 막혀 있다. 다른 방향을 살펴보자";
		toastTime = 3.0f;
		return;
		}
	}
	tables[occupiedTable]->Leave();
	exitStart = player->GetPosition();
	exitDestination = destination;
	if (forced) {
		const auto direction=exitDestination-exitStart;
		if (direction.x*direction.x+direction.z*direction.z>.001f)
			player->SetYaw(std::atan2(direction.x,direction.z)*57.2957795f);
	}
	exitTime = 0.0f;
	// v5 4.2·7.3: normal exit = Crawl_Exit over HideExitTime; a broken table rolls
	// the player out with Hide_PushOut (its clip length, 1.5 s).
	exitPushOut = forced;
	exitDuration = config.hideExitTime;
	if (forced && playerAnimator && playerCharacter.clips.contains("hideExit"))
		exitDuration = (std::max)(0.1f, playerAnimator->GetClipDuration(playerCharacter.Clip("hideExit")));
	player->SetMode(PlayerMode::Exiting);
	hearing->Emit(exitStart, 50.0f, SoundKind::Foot, true, config.FloorAt(exitStart.y));
	// 구르는 동안과 굴러 나온 직후 잠깐은 스티치에게 바로 잡히지 않는다.
	catchGraceRemaining = forced ? exitDuration + (levelScenario ? levelScenario->Tune("hidePushOutCatchGrace", 1.0f) : 1.0f) : 0.0f;
	if (forced) { toast = "테이블이 부서졌다. 스티치가 회복하기 전에 달아나자"; toastTime = 2.0f; }
}

void BabyDollApplication::ApplyTableVisuals()
{
	for (std::size_t index = 0; index < tables.size(); ++index)
	{
		if (deletedTables[index]) { space.obstacles[tables[index]->obstacleIndex].enabled=false; continue; }
		const bool broken = tables[index]->IsBroken();
		if(tables[index]->customVisual)
								{
												space.obstacles[tables[index]->obstacleIndex].enabled=!broken;
												if(!tables[index]->authored)tables[index]->GetGameObject()->GetComponent<TransformComponent>()->SetPosition(tables[index]->center);
												continue;
								}
		space.obstacles[tables[index]->obstacleIndex].enabled = !broken;
		BoxColliderComponent* collider = tableVisuals[index]->GetComponent<BoxColliderComponent>();
		if ((broken && collider) || (!broken && !collider))
		{
			GameObject* root = tableVisuals[index]->GetParent();
			const std::vector<GameObject*> oldChildren = root->GetChildren();
			for (GameObject* child : oldChildren) { world->DestroyGameObject(child); }
			tableVisuals[index] = Box("Table top", {}, { 320.0f, 35.0f, 240.0f }, { 0.19f, 0.30f, 0.30f }, root, !broken);
			if (!tableVisuals[index]) { physicsHealthy = false; continue; }
			if (!broken)
			{
				for (float x : { -140.0f, 140.0f })
				{
					for (float z : { -100.0f, 100.0f }) { Box("Table leg", { x, 50.0f, z }, { 14.0f, 100.0f, 14.0f }, { 0.42f, 0.25f, 0.12f }, root); }
				}
			}
		}
		TransformComponent* transform = tableVisuals[index]->GetComponent<TransformComponent>();
		transform->SetPosition(broken ? Vector3{ 25.0f, 12.0f, 20.0f } : Vector3{ 0.0f, 117.5f, 0.0f });
		transform->SetRotation(broken ? EulerAngles{ 0.0f, 18.0f, 9.0f } : EulerAngles{});
	}
}

void BabyDollApplication::Simulate(const PrototypeCommand& inputCommand, float deltaTime)
{
	// Publish simulation coordinates even on cutscene, traversal and caught
	// early returns. Render interpolation must never move the overlap probe.
	struct PublishOverlapPosition {
		ScenarioOverlapTriggers* overlaps;
		PlayerMoveComponent* player;
		~PublishOverlapPosition() { if (overlaps) overlaps->MovePlayer(player->GetPosition()); }
	} publish{scenarioOverlaps.get(), player};
	PrototypeCommand command=inputCommand;
	if (respawnWaiting)
	{
		const bool anyKey = !command.feet.empty() || command.forward != 0.0f || command.right != 0.0f || command.run
			|| command.interact || command.interactHeld || command.skip || command.pulse;
		if (!anyKey) { return; } // the world waits with the player
		respawnWaiting = false;
		playerWakeRemaining = playerAnimator && playerCharacter.clips.contains("wake") ? playerAnimator->GetClipDuration(playerCharacter.Clip("wake")) : 0.0f;
		wakeLockRemaining = playerWakeRemaining;
	}
	// v5 4.14: while Wake_Up plays (after the start screen or a respawn) the
	// player cannot move or interact yet; looking around still works.
	if (levelScenario && wakeLockRemaining > 0.0f && levelScenario->Tune("wakeInputLock", 1.0f) > 0.0f)
	{
		command.feet.clear(); command.forward = command.right = 0.0f;
		command.run = command.interact = command.interactHeld = false;
	}
	// 시퀀스가 화면 카메라를 잡은 동안(컷신)에는 어떤 경로로 틀었든 플레이어 행동 입력을 비운다
	// (Unreal bDisableMovementInput). 건너뛰기는 남긴다.
	if (world->IsRequestedCameraActive())
	{
		command.feet.clear(); command.forward = command.right = 0.0f;
		command.run = command.interact = command.interactHeld = command.pulse = false;
	}
	wakeLockRemaining = (std::max)(0.0f, wakeLockRemaining - deltaTime);
	catchGraceRemaining = (std::max)(0.0f, catchGraceRemaining - deltaTime);
	if(playerActionLockRemaining>0){command.feet.clear();command.forward=command.right=0;command.run=command.interact=command.interactHeld=false;playerActionLockRemaining=(std::max)(0.f,playerActionLockRemaining-deltaTime);}
	ScenarioPerformance::Scope profile("Simulate");
	if (progress.stage == EscapeStage::Cleared) { return; }
	gameTime += deltaTime;
	soundPulseTime = (std::max)(0.0f, soundPulseTime - deltaTime);
	doorCooldownRemaining = (std::max)(0.0f, doorCooldownRemaining - deltaTime);
	for (auto& time : footErrorTime) { time = (std::max)(0.0f, time - deltaTime); }
	previousPlayerPosition = player->GetPosition();
	previousPlayerYaw = player->GetYaw();
	previousMonsterPosition = brain->GetPosition();
	previousMonsterYaw = brain->GetYaw();
	hearing->BeginFrame();
	if (player->GetMode() == PlayerMode::Caught)
	{
		caughtTime += deltaTime;
		// 파쇄기 같은 함정 사망은 화면이 검게 바뀌고 '사망'을 보여 준 뒤 되살린다(UpdateWidgetLevelFade).
		if (caughtTime >= (caughtByHazard ? HazardDeathSeconds() : config.caughtDuration))
		{
			RestoreCheckpoint();
			// 엑셀 U3: 체크포인트 재시작 임팩트(2D). 리스폰 대기 화면에서도 들리게 메뉴 소리로 낸다.
			audio.PlayInterface("checkpoint_restart");
			ApplyFirstFootRule();
			// v5 4.14·8.7: after a death the doll sits at the checkpoint
			// (Wake_Sit) until any key; then Wake_Up plays with input locked.
			respawnWaiting = levelScenario && !OnlineActive() && levelScenario->Tune("respawnWaitForKey", 1.0f) > 0.0f;
		}
		return;
	}
	if (levelScenario && StepScenario(command, deltaTime)) { return; }
	if (command.interact) { UseHand(1); }
	if (player->GetMode() == PlayerMode::Hidden) { hiddenMoveForward = command.forward; hiddenMoveRight = command.right; }
	if (!command.interactHeld)
	{
		if (player->GetMode() == PlayerMode::Hidden && !IsOccupiedTableBeingSmashed()) { LeaveTable(false); }
		if (player->GetMode() == PlayerMode::Hanging) { traversal->Leave(*player, space, config); }
	}
	if(!traversal->IsActive()) {player->Step(command, orbit->GetYaw(), deltaTime, config, space, freeMove);}
	const bool crawlingBefore = traversal->IsActive() && traversal->GetLink() && traversal->GetLink()->kind == TraversalKind::Crawl;
	traversal->Step(command, deltaTime, config, space, *player);
	// crawl|<passage designID>: the player has just crawled into a passage. QA B1-10: the security-room
	// vent trigger (condition chasing) (hunt|) sends Stitch to break the room's door instead of giving up.
	if (levelScenario && contentScene && !crawlingBefore && traversal->IsActive() && traversal->GetLink() && traversal->GetLink()->kind == TraversalKind::Crawl)
		for (const auto& binding : contentScene->gameplay)
			if (binding.traversal >= 0 && std::size_t(binding.traversal) < traversal->links.size() && &traversal->links[binding.traversal] == traversal->GetLink())
			{ ScenarioEvent("crawl", binding.item.designID); break; }
	if (levelScenario) { StepBeltRide(deltaTime); }
	if (player->GetMode() == PlayerMode::Caught) { return; } // the belt shredder
	if (crawlingBefore && !traversal->IsActive() && !traversal->TurnedBack()) { passageUsed = true; } // the automatic crawl reached the far end
	for (int mistakeFoot : {player->GetMistakeFoot(), traversal->GetMistakeFoot()})
	{
		if (mistakeFoot >= 0) { footErrorTime[mistakeFoot] = 0.32f; }
	}
	if (player->GetMode() == PlayerMode::Exiting)
	{
		if(!AdvanceTableExit(deltaTime)) {
			occupiedTable=-1;
			if (godMode) { player->SetMode(PlayerMode::Moving); }
			else { BeginCaught(); return; }
		}
	}
	const bool hidden = player->GetMode() == PlayerMode::Hidden || traversal->IsHidden();
	const int playerFloor = player->GetMode() == PlayerMode::Hanging ? traversal->GetFloor() : config.FloorAt(player->GetPosition().y);
	const int monsterFloor = config.FloorAt(brain->GetPosition().y);
	heart->Step(traversal->IsActive()?traversal->GetSpeed():player->GetSpeed(), hidden, brain->GetState() == StitchState::Chase, brain->GetState() == StitchState::Suspicious,
		playerFloor==monsterFloor&&monsterPlaced?PrototypeMath::Distance(player->GetPosition(),brain->GetPosition()):100000.0f,deltaTime,config);
	footRadius = (hidden && player->GetMode() == PlayerMode::Hidden) ? 0.0f : HearingComponent::FootRadius(traversal->IsActive() ? traversal->GetSpeed() : player->GetSpeed(), config.maxSpeed, &config);
	hearing->Emit(player->GetPosition(), footRadius, SoundKind::Foot, true, playerFloor);
	hearing->Emit(player->GetPosition(), heart->GetSoundRadius(), SoundKind::Heart, true, playerFloor);
	const int mistakeCount = (traversal->IsActive() ? 0 : player->GetMistakeCount())
		+ static_cast<int>(traversal->MadeMistake()) + static_cast<int>(command.pulse);
	for (int i = 0; i < mistakeCount; ++i)
	{
		hearing->Emit(player->GetPosition(), config.wrongSoundRadius, SoundKind::Mistake, true, playerFloor);
		PlayReplicatedCue("mistake", player->GetPosition());
		soundPulseTime = 0.8f;
	}
	// Triggers set to "mistake" fire when the slip happens inside their volume.
	if (mistakeCount > 0 && levelScenario && contentScene) { ScenarioEvent("mistake", {}); }
	physicsProps.EmitPlayerBumps(*world,player->GetPosition(),player->GetAttemptedSpeed(),*objectSounds);
	const bool sameDoorFloor = std::abs(brain->GetPosition().y - layout.doorPosition.y) < 100.0f;
	const bool monsterAtDoor = doorEnabled && aiEnabled && monsterPlaced && sameDoorFloor && PrototypeMath::Distance(brain->GetPosition(), layout.doorPosition) < 370.0f;
	bool waitDoor = false;
	const bool monsterPatrolling = brain->GetState() == StitchState::Patrol;
	if (contentScene && levelScenario && aiEnabled && monsterPlaced && !levelScenario->Flag("stitch.nodoors")) // see StitchNavigation
	{
		for (auto& binding : contentScene->gameplay)
		{
			if (!binding.door || config.FloorAt(binding.item.transform.position.y) != monsterFloor
				|| (PrototypeMath::Distance(brain->GetPosition(), binding.item.transform.position) > 185.0f && StitchDoorGap(binding) > 120.0f)) { continue; }
			// Only the door his route runs through (or the one he is knocking on);
			// a stall door beside the toilet entrance is not in his way.
			const bool knocking = !levelScenario->knockID.empty() && binding.item.designID == levelScenario->knockID;
			if (knocking || brain->GetPath().empty() || StitchDoorOnPath(binding)) { waitDoor = UseScenarioDoor(binding, deltaTime) || waitDoor; }
		}
	}
	StepContentGameplay(deltaTime);
	objectSounds->Step(deltaTime, *hearing, config);
	if (exitDoor) { exitDoor->Step(deltaTime, PrototypeMath::Distance(player->GetPosition(), layout.doorPosition) < 100.0f || monsterAtDoor); }
	ApplyProgressVisuals();
	soundRadius = (std::max)(footRadius, heart->GetSoundRadius());
	if (aiEnabled&&monsterPlaced)
	{
		StitchObservation observation;
		observation.playerPosition = player->GetPosition();
		observation.playerFloor = playerFloor;
		observation.hidden = hidden;
		// Design: reading the cargo card takes a moment (cargoReadSeconds) and
		// walking away cancels it. While it reads, Stitch closes in but cannot
		// catch; the accepted card starts the ending.
		observation.catchBlocked = levelScenario && levelScenario->cargoRead > 0;
		observation.breakableTable = occupiedTable >= 0 && tables[occupiedTable]->IsBreakableOccupancy();
		observation.heartBPM = heart->GetBPM();
		observation.sound = hearing->Hear(brain->GetPosition(), monsterFloor);
		// 1F: from the TRG01_04 cinematic (Stitch walks to the hall radio and smashes it)
		// until TRG01_05 or toilet.arrival ends the smash loop, the radio outranks the
		// player: footsteps, heartbeat and wrong steps do not pull him off it.
		// Not gated on radio.broadcast: TRG01_03 sets it and may not have fired.
		if (levelScenario && observation.sound && observation.sound->player && !levelScenario->Flag("broken:radio.target")
			&& (levelScenario->Flag("smashloop:radio.target")
				|| ((levelScenario->moving || levelScenario->scriptMonster) && levelScenario->moveID == "radio.target"))) { observation.sound.reset(); }
		if(levelScenario && levelScenario->Flag("chase") && (levelScenario->cut>0 || levelScenario->moving || levelScenario->scriptMonster) && (!observation.sound || observation.sound->kind!=SoundKind::Lure)) observation.sound=SoundStimulus{player->GetPosition(),99999,SoundKind::Foot,playerFloor,true,hearing->GetSequence()+1,false,true,100,StitchState::Chase};
		observation.inCrawl = traversal->GetLink()&&traversal->GetLink()->kind==TraversalKind::Crawl;
		observation.onLadder = player->GetMode() == PlayerMode::Ladder;
		if (levelScenario)
		{
			const Vector3 ray = player->GetPosition() - brain->GetPosition();
			const float distance = ray.Length();
			observation.catchOccluded = distance > 1 && space.CameraDistance(brain->GetPosition() + Vector3{0, 60, 0}, ray / distance, distance, 0) < distance - 1;
		}
		GameplaySpace navigation = levelScenario && contentScene ? StitchNavigation(brain->GetState()) : space;
		if (exitDoor) { navigation.obstacles[doorObstacle].enabled = false; }
		if (waitDoor || (monsterPatrolling && monsterAtDoor && !exitDoor->IsPassable())) { brain->Hold(deltaTime, config, space); }
		else { brain->Step(observation, deltaTime, config, navigation); }
		if (brain->GetState() == StitchState::Chase) { heart->OnDetected(); }
		// First of two strikes: the table takes its damaged look; the second
		// strike at smashTime breaks it (below).
		if (IsOccupiedTableBeingSmashed() && !tables[occupiedTable]->IsDamaged()
			&& brain->GetActionTime() >= (std::min)(config.smashStrikeTime, config.smashTime))
		{
			tables[occupiedTable]->Strike();
			PlayReplicatedCue("table_hit", tables[occupiedTable]->center); // 첫 타격: 금이 가는 타격음, 두 번째에 부서짐(table_break)
			StitchImpactShake(tables[occupiedTable]->center, 0.75f);
		}
		if (brain->DidBreakTable() && occupiedTable >= 0)
		{
			tables[occupiedTable]->Break();
			objectSounds->Trigger("table" + std::to_string(occupiedTable), "table", "Break", tables[occupiedTable]->center);
			// No second shake: only the first strike of the Smash thuds.
			ApplyTableVisuals();
			LeaveTable(true);
		}
		if (brain->HasCaughtPlayer() && !godMode && catchGraceRemaining <= 0.0f)
		{
			BeginCaught();
		}
	}
	for (const ObjectAudioEvent& event : objectSounds->DrainAudioEvents()) { PlayReplicatedCue(event.sfxID, event.position, event.volumeScale, event.wav); }
	BabyDollAudioFrame soundFrame;
	soundFrame.playerPosition = player->GetPosition();
	soundFrame.monsterPosition = brain->GetPosition();
	soundFrame.mode = player->GetMode();
	soundFrame.action = brain->GetAction();
	soundFrame.monsterState = brain->GetState();
	soundFrame.bpm = heart->GetBPM();
	soundFrame.heartbeat = !playerUi || playerUi->heartSound;
	soundFrame.basement = levelScenario && levelScenario->chapter >= 2;
	// 벨트(1 하행, 2 상행)나 장치(3)에 실려 가는 동안은 몸이 밀려도 발소리는 스스로 걷는 속도로만 센다.
	if (levelScenario && levelScenario->ride >= 1 && levelScenario->ride <= 3)
	{
		const Vector3 walk = player->GetVelocity();
		soundFrame.ownWalkSpeed = levelScenario->ride == 3 ? 0.0f : std::hypot(walk.x, walk.z);
	}
	soundFrame.strideCm = config.dollStrideLength;
	soundFrame.ladderStepCm = config.ladderStep;
	soundFrame.maxSpeed = config.maxSpeed;
	const bool monsterActionAudible = aiEnabled || (levelScenario && CurrentStitchControl() == StitchControl::LureSmash);
	soundFrame.monsterEnabled = monsterActionAudible && monsterPlaced;
	// 상행 벨트에서 벽을 짚으며 따라 올라오는 대본 구간도 추격이다(추격 음악·숨소리). 이때는 AI가 꺼져 있어 따로 켠다.
	if (levelScenario && levelScenario->monsterBelt >= 0.0f && monsterPlaced) { soundFrame.monsterEnabled = true; soundFrame.monsterState = StitchState::Chase; }
	soundFrame.hidden = hidden;
	soundFrame.sameFloor = playerFloor == config.FloorAt(brain->GetPosition().y);
	audioObstructionTimer -= deltaTime;
	if (audioObstructionTimer <= 0.0f)
	{
		audioObstructionTimer = 0.1f;
		const Vector3 ear = player->GetPosition() + Vector3{0.0f, hidden || player->GetMode() == PlayerMode::Crawling ? 55.0f : 105.0f, 0.0f};
		const Vector3 ray = brain->GetPosition() + Vector3{0.0f, 200.0f, 0.0f} - ear;
		const float distance = ray.Length();
		monsterAudioOccluded = !soundFrame.sameFloor || (monsterActionAudible && distance > 15.0f && distance < 3200.0f && space.CameraDistance(ear, ray / distance, distance, 4.0f) < distance - 15.0f);
	}
	soundFrame.occluded = monsterAudioOccluded;
	audio.Step(deltaTime, soundFrame);
	CheckContentCheckpoints();
}

BabyDollApplication::CrawlExitShot BabyDollApplication::ChooseCrawlExitShot(int index, bool back) const
{
	CrawlExitShot result;
	result.link = index;
	result.reverse = back;
	if (index < 0 || index >= static_cast<int>(traversal->links.size())) { return result; }
	const TraversalLink& link = traversal->links[index];
	const Vector3 entry = back ? link.end : link.start;
	const Vector3 mouth = back ? link.start : link.end;
	Vector3 travel = mouth - entry;
	travel.y = 0.0f;
	const float length = travel.Length();
	if (length < 1.0f) { return result; }
	travel = travel / length;
	result.travel = travel;
	const Vector3 side{ travel.z, 0.0f, -travel.x };
	// What the shot must show: the doll inside the opening, the mouth, and where it stands up.
	const Vector3 aim = mouth + travel * 35.0f + Vector3{ 0.0f, 45.0f, 0.0f };
	const Vector3 inside = mouth - travel * 25.0f + Vector3{ 0.0f, 30.0f, 0.0f };
	const Vector3 stand = mouth + travel * 80.0f + Vector3{ 0.0f, 70.0f, 0.0f };
	const auto clear = [&](const Vector3& from, const Vector3& to, float radius, float slack)
	{
		Vector3 direction = to - from;
		const float distance = direction.Length();
		if (distance < 1.0f) { return true; }
		direction = direction / distance;
		float available = space.CameraDistance(from, direction, distance, radius);
		available = cameraCeiling.Clip(from, direction, available, radius);
		return available >= distance - slack;
	};
	float best = -1e9f;
	for (const float angle : { 45.0f, 30.0f, 60.0f, 75.0f, 15.0f })
		for (const float sign : { 1.0f, -1.0f })
			for (const float distance : { 270.0f, 230.0f, 190.0f, 150.0f })
				for (const float height : { 150.0f, 185.0f, 120.0f })
				{
					const float radians = angle * 0.01745329252f;
					const Vector3 eye = mouth + (travel * std::cos(radians) + side * (sign * std::sin(radians))) * distance + Vector3{ 0.0f, height, 0.0f };
					// The camera's own arm (from the mouth) must be free, as BlendFixed checks it.
					if (!clear(aim, eye, 18.0f, 1.0f)) { continue; }
					const int seen = int(clear(eye, inside, 0.0f, 12.0f)) + int(clear(eye, aim, 0.0f, 8.0f)) + int(clear(eye, stand, 0.0f, 8.0f));
					if (seen < 2) { continue; }
					const float score = seen * 1000.0f + distance - std::abs(angle - 45.0f) * 3.0f - std::abs(height - 150.0f) * 1.5f + (sign > 0.0f ? 0.5f : 0.0f);
					if (score > best)
					{
						best = score;
						result.eye = eye;
						result.aim = aim;
						result.valid = true;
					}
				}
	return result;
}

const std::vector<ObjectID>& BabyDollApplication::CrawlLids(int index)
{
	if (const auto found = crawlLids.find(index); found != crawlLids.end()) { return found->second; }
	auto& lids = crawlLids[index];
	if (index < 0 || index >= static_cast<int>(traversal->links.size())) { return lids; }
	const TraversalLink& link = traversal->links[index];
	Vector3 travel = link.end - link.start;
	travel.y = 0.0f;
	const float length = travel.Length();
	if (link.kind != TraversalKind::Crawl || length < 1.0f) { return lids; }
	travel = travel / length;
	const Vector3 side{ travel.z, 0.0f, -travel.x };
	const Vector3 middle = (link.start + link.end) * 0.5f;
	for (const auto& object : world->GetGameObjects())
	{
		const auto* mesh = object->GetComponent<StaticMeshComponent>();
		const auto* transform = object->GetComponent<TransformComponent>();
		if (!mesh || !transform || !mesh->GetStaticMesh() || !object->GetChildren().empty() || !object->IsActiveInHierarchy()) { continue; }
		const Matrix4x4 matrix = transform->GetWorldMatrix();
		if (PrototypeMath::Distance(matrix.TransformPoint({}), middle) > 800.0f) { continue; }
		Vector3 low{ 1e9f, 1e9f, 1e9f }, high{ -1e9f, -1e9f, -1e9f };
		float along0 = 1e9f, along1 = -1e9f, across0 = 1e9f, across1 = -1e9f;
		for (const auto& vertex : mesh->GetStaticMesh()->vertices)
		{
			const Vector3 p = matrix.TransformPoint(vertex.position);
			low = { (std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z) };
			high = { (std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z) };
			const Vector3 flat{ p.x - link.start.x, 0.0f, p.z - link.start.z };
			along0 = (std::min)(along0, flat.Dot(travel)); along1 = (std::max)(along1, flat.Dot(travel));
			across0 = (std::min)(across0, flat.Dot(side)); across1 = (std::max)(across1, flat.Dot(side));
		}
		// Above the crawling doll's back, under the room's ceiling, small, and
		// covering a real stretch of the passage (a cabinet's top edge is not a lid).
		const float floor = (std::min)(link.start.y, link.end.y);
		const float covered = (std::min)(along1, length + 20.0f) - (std::max)(along0, -20.0f);
		if (low.y - floor >= 30.0f && high.y - floor <= 260.0f && high.x - low.x <= 600.0f && high.z - low.z <= 600.0f &&
			covered >= 80.0f && across0 < 60.0f && across1 > -60.0f)
		{
			lids.push_back(object->GetObjectID());
		}
	}
	return lids;
}

void BabyDollApplication::SetCrawlCutaway(int index)
{
	if (index == crawlCutawayLink) { return; }
	const auto apply = [&](int link, bool hidden)
	{
		if (link < 0) { return; }
		for (const ObjectID& id : CrawlLids(link))
			if (GameObject* object = world->FindGameObject(id))
			{
				object->SetActive(!hidden);
				// The camera-blocking mark may sit on the mesh or on the node above it.
				for (const GameObject* owner = object; owner; owner = owner->GetParent())
				{
					const std::string key = "ceiling:" + owner->GetObjectID().ToString();
					if (cameraCeiling.Has(key)) { cameraCeiling.SetEnabled(key, !hidden); break; }
				}
			}
	};
	apply(crawlCutawayLink, false);
	crawlCutawayLink = index;
	apply(crawlCutawayLink, true);
}

void BabyDollApplication::Present(float deltaTime)
{
	// v5 4.14 start screen: the camera faces the seated doll; the menu sits on
	// the left so the doll stays visible. Start turns the camera back.
	if (StartScreenOpen() && orbit && player) { orbit->ApplyRemoteLook(player->GetYaw() + 180.0f, 8.0f); }
	const float interpolation = paused || inspect ? 1.0f : std::clamp(accumulator / FixedStep, 0.0f, 1.0f);
	const Vector3 playerPosition = Vector3::Lerp(previousPlayerPosition, player->GetPosition(), interpolation);
	const Vector3 monsterPosition = Vector3::Lerp(previousMonsterPosition, brain->GetPosition(), interpolation);
	audio.UpdateMonsterPosition(monsterPosition);
	// QA UI-03: while Stitch rides the belt up to the player (or a trigger sets cctv.force), the rear CCTV shows
	// even with the "추격 CCTV 화면" setting off, so his climb can be seen without headphones.
	const bool forcedRear = levelScenario && (levelScenario->monsterBelt >= 0.0f || levelScenario->Flag("cctv.force"));
	if (inspect || player->GetMode() == PlayerMode::Caught || (!rearCamEnabled && !forcedRear)) { rearView->Clear(); }
	else if (progress.stage != EscapeStage::Cleared && !rearView->Step(brain->GetState() == StitchState::Chase || (levelScenario && (levelScenario->Flag("chase") || levelScenario->monsterBelt >= 0.0f)) || forcedRear, previewRear, playerPosition, monsterPosition, brain->GetYaw(), paused ? 0.0f : deltaTime, config, space))
	{
		toast = "후방 카메라를 준비하지 못했다"; toastTime = 3.0f;
	}
	ApplyScenarioEnvironment();
	// 스티치가 있는 방. 조명은 같은 방(또는 방 밖)일 때만 반응해 벽 너머 조명이 깜빡이지 않는다.
	const int stitchRoom = FindProximityLightRoom(lampRooms, monsterPosition);
	// 엔딩의 마지막 컷을 유지하는 동안에는 주변 조명도 마지막 밝기에 둔다.
	const bool holdSequenceLighting = ScenarioSequenceHoldingLastFrame();
	for (std::size_t index = 0; index < lamps.size(); ++index)
	{
		ProximityLightComponent* lamp = lamps[index];
		if (index < deletedLamps.size() && deletedLamps[index]) { continue; }
		Vector3 lampMonster = monsterPosition;
		bool lampCreature = monsterPlaced;
		// 대본이 튼 컷신이 밝기를 정하는 조명은 재생 중 근접 반응(밝기, 불꽃, 재질)과 지직거림을 멈춘다.
		const bool sequenceLamp = std::ranges::find(sequenceLights, lamp->GetGameObject()->GetObjectID()) != sequenceLights.end();
		if (!holdSequenceLighting && !sequenceLamp && !(levelScenario && OnlineGuest() && online->hasRemoteCamera))
		{
			const int monsterRoom = stitchRoom;
			const bool lampEnabled = lightsEnabled && !inspect && lampCreature;
			// Lights flicker while Stitch is near. Only lights a scenario named
			// with lightoff|<id> go dark, and stay dark (no flicker near Stitch).
			const bool switchedOff = levelScenario && levelScenario->Flag("lightoff:" + lamp->GetGameObject()->GetObjectID().ToString());
			// 꺼진 조명(조명 단계 등)은 스티치가 와도 깜빡이거나 스파크를 튀기지 않는다.
			const LightComponent* bulb = lamp->GetGameObject()->GetComponent<LightComponent>();
			const bool bulbOn = !bulb || bulb->IsEnabled();
			lamp->Step(lampMonster, paused ? 0.0f : deltaTime, lampEnabled && !switchedOff && bulbOn, config, monsterRoom, switchedOff);
		}
		const Vector3 source = lamp->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform().position;
		const bool audible = !paused && !inspect && OnlineAudioLive() && progress.stage != EscapeStage::Cleared && !sequenceLamp;
		const float gain = CalculateLampNoiseGain(lamp->GetOutputIntensity(), lamp->GetBaseIntensity(), source, playerPosition, audible,
			lamp->GetNoiseVolume(), lamp->GetNoiseMinDistance(), lamp->GetNoiseMaxDistance());
		audio.UpdateLampNoise(index, source, gain, lamp->GetNoiseWav(), lamp->GetNoiseMinDistance(), lamp->GetNoiseMaxDistance());
		// 깜빡이던 조명이 다시 켜지며 스파크를 튀기는 순간 "탁" (엑셀 A3). 조명 깜빡임은 각자 화면에서 돌므로 로컬로만 낸다.
		if (lamp->TakeSparkFired() && audible) { audio.Play("spark", source); }
	}
	playerObject->GetComponent<TransformComponent>()->SetPosition(playerPosition);
	const float playerYaw = player->GetMode()==PlayerMode::Ladder ? player->GetYaw() : PrototypeMath::ApproachAngle(previousPlayerYaw, player->GetYaw(), interpolation);
	playerObject->GetComponent<TransformComponent>()->SetRotation({ 0.0f, playerYaw, 0.0f });
	const PlayerMode mode = player->GetMode();
	const bool lowPose = mode == PlayerMode::Hidden || mode == PlayerMode::Exiting
		|| (traversal->GetLink() && traversal->GetLink()->kind == TraversalKind::Crawl);
	auto* playerFillTransform = playerFillLight->GetGameObject()->GetComponent<TransformComponent>();
	// Height, range and on/off come from the prefab's Player local fill. Low poses keep the old
	// proportions (138 -> 86 cm high, 180 -> 125 cm range). A value changed in the inspector since
	// the last frame is taken as the new standing value, so the light can be tuned during Play.
	constexpr float LowHeight = 86.0f / 138.0f, LowRange = 125.0f / 180.0f;
	const Vector3 shownPosition = playerFillTransform->GetPosition();
	if (PrototypeMath::Distance(shownPosition, playerFill.appliedPosition) > 0.01f)
	{
		playerFill.position = shownPosition;
		if (lowPose) { playerFill.position.y /= LowHeight; }
	}
	if (std::abs(playerFillLight->GetRange() - playerFill.appliedRange) > 0.01f)
	{
		playerFill.range = playerFillLight->GetRange() / (lowPose ? LowRange : 1.0f);
	}
	if (playerFillLight->IsEnabled() != playerFill.appliedEnabled) { playerFill.enabled = playerFillLight->IsEnabled(); }
	playerFill.appliedPosition = { playerFill.position.x, playerFill.position.y * (lowPose ? LowHeight : 1.0f), playerFill.position.z };
	playerFill.appliedRange = playerFill.range * (lowPose ? LowRange : 1.0f);
	playerFill.appliedEnabled = playerFill.enabled && !inspect && mode != PlayerMode::Caught;
	playerFillTransform->SetPosition(playerFill.appliedPosition);
	playerFillLight->SetRange(playerFill.appliedRange);
	playerFillLight->SetEnabled(playerFill.appliedEnabled);
	const float playerSpeed = traversal->IsActive() ? traversal->GetSpeed() : player->GetSpeed();
	const float characterElapsed = !paused || (playerUi && (StartScreenOpen() || respawnWaiting)) ? deltaTime : 0.0f;
	if (playerAnimator) { PresentPlayerCharacter(characterElapsed, playerSpeed); }
	else doll->Present(playerPosition, playerSpeed, playerYaw, traversal->UsesFixedCamera()?playerYaw:orbit->GetYaw(), mode, paused ? 0.0f : deltaTime, config,
		std::clamp((heart->GetBPM()-90.0f)/30.0f,0.0f,1.0f),player->GetLastFoot(),traversal->GetLink()&&traversal->GetLink()->kind==TraversalKind::Crawl,
		player->IsStumbling() ? (footErrorTime[1] - footErrorTime[0]) / 0.32f : 0.0f);
	monsterObject->GetComponent<TransformComponent>()->SetPosition(monsterPosition);
	const float monsterYaw = PrototypeMath::ApproachAngle(previousMonsterYaw, brain->GetYaw(), interpolation);
	const bool chasing = brain->GetState() == StitchState::Chase;
	const bool showThreat = !inspect && mode != PlayerMode::Caught && progress.stage != EscapeStage::Cleared;
	const float chaseTarget = chasing && showThreat ? 1.0f : 0.0f;
	chaseViewWeight += (chaseTarget - chaseViewWeight) * PrototypeMath::Response(chaseTarget > chaseViewWeight ? 10.0f : 4.0f, deltaTime);
	const float presentedMonsterYaw = mode == PlayerMode::Caught ? caughtCamera->GetFacingYaw() : monsterYaw;
	monsterObject->GetComponent<TransformComponent>()->SetRotation({ 0.0f, presentedMonsterYaw + visualYawOffset, 0.0f });
	float playbackRate = 1.0f;
	// 대본이 튼 컷신이 Stitch를 움직이는 동안 자세는 컷신이 정한다(StartScenarioSequence).
	if (!inspect && mode != PlayerMode::Caught && !sequenceDrivesMonster)
	{
		monsterAnimationSpeed += (brain->GetSpeed() - monsterAnimationSpeed) * PrototypeMath::Response(10.0f, paused ? 0.0f : deltaTime);
		if (monsterAnimationSpeed > 35.0f) { monsterLocomoting = true; }
		else if (monsterAnimationSpeed < 15.0f) { monsterLocomoting = false; }
		const StitchAction action = brain->GetAction();
		if (StitchCreatureAnimation::Supports(stitchCharacter))
		{
			if (creatureAnimationTarget != animator) { creatureAnimation.Reset(); creatureAnimationTarget = animator; }
			StitchCreatureAnimation::Input input;
			input.state = brain->GetState();
			input.action = action;
			input.actionTime = brain->GetActionTime();
			const auto control = levelScenario ? CurrentStitchControl() : StitchControl::Brain;
			input.lureSmashing = control == StitchControl::LureSmash;
			input.locomoting = monsterLocomoting;
			input.locomotionRate = std::clamp(monsterAnimationSpeed / (input.state == StitchState::Patrol ? config.patrolSpeed : config.chaseSpeed), 0.55f, 1.6f);
			input.roarTime = config.roarTime;
			input.deltaTime = paused ? 0.0f : deltaTime;
			// 대본·문 두드리기가 정한 포효는 연출이므로 촉수가 닫혀 있어도 Scream을 낸다(AI의 정찰 포효는 Listen).
			input.scripted = control != StitchControl::Brain && control != StitchControl::LureSmash;
			input.climbing = levelScenario && levelScenario->monsterBelt >= 0.0f && !monsterBeltStepping;
			if (input.climbing && !paused && deltaTime > 0.0f)
			{
				const float speed = PrototypeMath::Distance(monsterPosition, climbLastPosition) / deltaTime;
				climbSpeed = climbWasClimbing ? climbSpeed + (speed - climbSpeed) * PrototypeMath::Response(8.0f, deltaTime) : 0.0f;
			}
			climbWasClimbing = input.climbing;
			climbLastPosition = monsterPosition;
			input.climbSpeed = climbSpeed;
			playbackRate = creatureAnimation.Update(*animator, stitchCharacter, input);
			stitchAnimationRole = creatureAnimation.GetRole();
		}
		else {
		std::string_view role = !monsterLocomoting ? "idle" : brain->GetState() == StitchState::Patrol ? "walk" : "run";
		std::string_view clip = role == "idle" ? "Scissorman_Idle" : role == "walk" ? "Scissorman_Walk" : "Scissorman_Run";
		if (action == StitchAction::Smashing) { role = "smash"; clip = "Scissorman_SimplesAttack"; }
		if (action == StitchAction::Looking || action == StitchAction::Roaring)
		{
			role = action == StitchAction::Looking ? "look" : "roar";
			clip = "Scissorman_ReactPlayer";
		}
		if (stitchCharacter.IsCustom())
		{
			if (!stitchCharacter.clips.contains(std::string(role))) { role = "idle"; }
			clip = stitchCharacter.Clip(role);
		}
		const bool locomotion = role == "walk" || role == "run";
		const bool wasLocomotion = stitchAnimationRole == "walk" || stitchAnimationRole == "run";
		const bool loop = !stitchCharacter.IsCustom() || locomotion || role == "idle";
		if(role!=stitchAnimationRole || animator->GetClipName()!=clip)
			animator->Play(clip, 0.22f, loop, locomotion && wasLocomotion, !loop && role != stitchAnimationRole);
		stitchAnimationRole = role;
		if (locomotion) { playbackRate = std::clamp(monsterAnimationSpeed / (role == "walk" ? config.patrolSpeed : config.chaseSpeed), 0.55f, 1.6f); }
		}
	}
	if (!sequenceDrivesMonster) { animator->Step(paused && !inspect ? 0.0f : deltaTime, playbackRate); }
	const bool voxelMonster=useVoxelStitch&&!inspect&&!stitchCharacter.IsCustom();
	const float importedScale=voxelMonster?0.001f:monsterScale;
	monsterVisual->GetComponent<TransformComponent>()->SetScale({importedScale,importedScale,importedScale});
	const float stitchScale=voxelMonster?1.0f:0.001f;
	stitchVisualObject->GetComponent<TransformComponent>()->SetScale({stitchScale,stitchScale,stitchScale});
	stitchVisualObject->GetComponent<TransformComponent>()->SetRotation({0.0f,-visualYawOffset,0.0f});
	if (mode != PlayerMode::Caught || !voxelMonster)
	{
		stitchVisual->Present(brain->GetState(),brain->GetAction(),PrototypeMath::Distance(playerPosition,monsterPosition),brain->GetSpeed(),paused?0.0f:deltaTime);
	}
	if (keyVisual && !progress.HasKey())
	{
		keyVisual->GetComponent<TransformComponent>()->SetPosition(layout.keyPosition + Vector3{0.0f, 105.0f + 12.0f * std::sin(gameTime * 2.0f), 0.0f});
		keyVisual->GetComponent<TransformComponent>()->SetRotation({0.0f, gameTime * 45.0f, 0.0f});
	}
	if (soundRing)
	{
		// 0 배율의 역행렬이 렌더 경로로 전달되지 않게 보이지 않을 정도의 최소 반경을 쓴다.
		// v5 8.2: 적이 듣는 반경 = max(발소리, 심장 소리), 심박 150에서 1500cm.
		// 화면에는 SoundRingAppearanceComponent.maxRadius(기본 400cm)까지만 그린다. 매 프레임 읽어 Play 중 수정도 반영한다.
		const auto* ringAppearance = soundRing->GetComponent<SoundRingAppearanceComponent>();
		const float shownRadius = (std::min)(soundRadius, ringAppearance ? ringAppearance->maxRadius : SoundRingAppearanceComponent::DefaultMaxRadius);
		// 연출 중 HUD 숨김(컷·시작 연출)이면 반경을 함께 줄여 숨긴다. 벽 너머 표시도 이 반경을 따른다.
		const float radius = (std::max)(0.001f, inspect ? 0.0f : shownRadius / 100.0f * cinematicHide.Alpha());
		// 링은 평평한 띠라 경사·턱이 있는 바닥(지하 컨베이어 경사 등)에서는 바닥 아래로 묻힌다.
		// 링 둘레와 중간의 바닥 높이 중 가장 높은 곳(같은 층, 60cm 이내) 위에 띄운다.
		float ringHeight = playerPosition.y;
		for (int sample = 0; sample < 17 && shownRadius > 1.0f; ++sample)
		{
			const float reach = sample == 0 ? 0.0f : shownRadius * (sample <= 8 ? 1.0f : 0.5f);
			const float angle = static_cast<float>(sample % 8) * 0.785398163f;
			const Vector3 point = playerPosition + Vector3{ std::sin(angle) * reach, 0.0f, std::cos(angle) * reach };
			if (const auto ground = space.GroundHeight(point, playerPosition.y); ground && std::abs(*ground - playerPosition.y) < 60.0f)
				ringHeight = (std::max)(ringHeight, *ground);
		}
		soundRing->GetComponent<TransformComponent>()->SetPosition({ playerPosition.x, ringHeight + 3.0f, playerPosition.z });
		soundRing->GetComponent<TransformComponent>()->SetScale({ radius, 1.0f, radius });
		// 링 색은 마지막으로 디딘 발을 따른다: 왼발 파랑, 오른발 빨강. 멈춰서 순서가 초기화돼도 마지막 색을 유지한다.
		const int ringFoot = player->GetLastFoot();
		if (ringFoot >= 0 && ringFoot != soundRingFoot && soundRingMaterials[ringFoot])
		{
			soundRingFoot = ringFoot;
			std::vector<GameObject*> parts{ soundRing };
			while (!parts.empty())
			{
				GameObject* part = parts.back();
				parts.pop_back();
				if (auto* mesh = part->GetComponent<StaticMeshComponent>()) { mesh->SetMaterial(0, soundRingMaterials[ringFoot]); }
				parts.insert(parts.end(), part->GetChildren().begin(), part->GetChildren().end());
			}
		}
	}
	PresentLurePath();
	if (objectRings)
	{
		if (inspect || StartScreenOpen()) { objectRings->Clear(); }
		else { objectRings->Present(paused ? 0.0f : deltaTime); }
	}
	const Vector3 target = inspect ? monsterPosition + Vector3{ 0.0f, 155.0f, 0.0f } : playerPosition + Vector3{ 0.0f, config.cameraAimHeight, 0.0f };
	if (mode == PlayerMode::Caught && !inspect && !caughtByHazard)
	{
		Vector3 head;
		// 곰돌이는 촉수와 벌어진 몸을 담고, 가져온 모델은 애니메이션 머리를 추적한다.
		const bool hasHead = (!stitchCharacter.anchorNode.empty() && animator->TryGetNodeWorldPosition(stitchCharacter.anchorNode, head))
			|| animator->TryGetNodeWorldPosition("Head2", head) || animator->TryGetNodeWorldPosition("Head", head);
		// Creature는 머리만 잡으면 화면을 가득 채워 촉수가 잘린다. 머리보다 조금 아래를 겨누고 키에 비례해 물러선다.
		const bool creature = StitchCreatureAnimation::Supports(stitchCharacter);
		const std::optional<Vector3> face = voxelMonster ? std::optional<Vector3>{monsterPosition+Vector3{0.0f,config.caughtTentacleAimHeight,0.0f}+PrototypeMath::Direction(caughtCamera->GetFacingYaw())*35.0f}
			: creature ? std::optional<Vector3>{ hasHead ? head - Vector3{ 0.0f, monsterHeight * 0.1f, 0.0f } : monsterPosition + Vector3{ 0.0f, CreatureCaughtAimHeight(monsterHeight), 0.0f } }
			: hasHead ? std::optional<Vector3>{ head + Vector3{ 0.0f, 12.0f, 0.0f } } : std::nullopt;
		const std::optional<CaughtCameraFraming> framing = voxelMonster ? std::optional<CaughtCameraFraming>{
			CaughtCameraFraming{config.caughtTentacleDistance,config.caughtTentacleMinimumDistance,config.caughtTentacleFov,4.0f}}
			: creature ? std::optional<CaughtCameraFraming>{ CreatureCaughtFraming(monsterHeight) } : std::nullopt;
		caughtCamera->Present(*camera, caughtTime, config, face, framing);
		if (voxelMonster)
		{
			stitchVisual->PresentCapture(caughtTime);
		}
	}
	else
	{
		orbit->Present(*camera, target, std::clamp(player->GetSpeed() / config.maxSpeed, 0.0f, 1.0f), deltaTime, config, space, inspect);
		auto shot = !inspect ? traversal->GetCameraShot(playerPosition) : std::nullopt;
		// Leaving a crawl passage the camera behind the doll is on the wrong side of
		// the wall it crawls through. Near the far mouth cut to a shot from the room
		// it opens into; after standing up keep it until the orbit camera has room
		// behind the doll, then blend back.
		if (const TraversalLink* crawl = traversal->IsActive() ? traversal->GetLink() : nullptr; !inspect && crawl && crawl->kind == TraversalKind::Crawl && crawl->cameraAlongPassage && !crawl->authoredFixedCamera)
		{
			if (crawlExit.link != traversal->GetActiveIndex() || crawlExit.reverse != traversal->IsReverse())
			{
				crawlExit = ChooseCrawlExitShot(traversal->GetActiveIndex(), traversal->IsReverse());
			}
			SetCrawlCutaway(traversal->GetActiveIndex());
			crawlExit.hold = 0.0f;
			crawlExit.last = playerPosition;
			if (crawlExit.valid && !crawlExit.cut)
			{
				// Cut once the exit shot sees the doll (it is under or past the wall it
				// crawls through), or near the far mouth in any case. No cutting back.
				const Vector3 mouth = traversal->IsReverse() ? crawl->start : crawl->end;
				const float length = PrototypeMath::Distance(crawl->start, crawl->end);
				const float remaining = (mouth - playerPosition).Dot(crawlExit.travel);
				const Vector3 body = playerPosition + Vector3{ 0.0f, 30.0f, 0.0f };
				Vector3 look = body - crawlExit.eye;
				const float distance = look.Length();
				bool seen = distance > 1.0f;
				if (seen)
				{
					look = look / distance;
					float available = space.CameraDistance(crawlExit.eye, look, distance, 0.0f);
					available = cameraCeiling.Clip(crawlExit.eye, look, available, 0.0f);
					seen = available >= distance - 10.0f;
				}
				crawlExit.cut = remaining <= 70.0f || (seen && remaining <= 0.75f * length);
			}
			if (crawlExit.valid && crawlExit.cut)
			{
				shot = TraversalCameraShot{ crawlExit.eye, crawlExit.aim, shot ? shot->fov : 65.0f, 0.0f };
			}
		}
		else if (!inspect && crawlExit.valid && crawlExit.hold >= 0.0f && mode == PlayerMode::Moving && !traversal->IsActive() &&
			PrototypeMath::Distance(playerPosition, crawlExit.last) < 80.0f) // a jump is a teleport (checkpoint, respawn)
		{
			crawlExit.last = playerPosition;
			if (!crawlExit.snapped)
			{
				crawlExit.snapped = true;
				crawlExit.yaw = std::atan2(crawlExit.travel.x, crawlExit.travel.z) * 57.2957795f;
				orbit->SnapYaw(crawlExit.yaw);
				crawlExit.pitch = orbit->GetPitch();
				crawlExit.stood = playerPosition;
			}
			crawlExit.hold += paused ? 0.0f : deltaTime;
			const Vector3 from = playerPosition + Vector3{ 0.0f, config.cameraAimHeight, 0.0f };
			const float pitch = 12.0f * 0.01745329252f;
			const Vector3 back = crawlExit.travel * -std::cos(pitch) + Vector3{ 0.0f, std::sin(pitch), 0.0f };
			const float need = config.cameraDistance * 0.55f;
			float room = space.CameraDistance(from, back, need, 18.0f);
			room = cameraCeiling.Clip(from, back, room, 18.0f);
			// Any look input gives the view back: aiming (and so choosing what to use)
			// goes by the camera.
			const bool looked = std::abs(std::remainder(orbit->GetYaw() - crawlExit.yaw, 360.0f)) > 3.0f ||
				std::abs(orbit->GetPitch() - crawlExit.pitch) > 3.0f;
			// Hold while there is no room for the orbit camera, but give the view back
			// once the player walks off or turns the view, and after 2.5 s at most.
			const bool walked = PrototypeMath::Distance(playerPosition, crawlExit.stood) > 40.0f;
			if (!looked && !walked && crawlExit.hold < 2.5f && (crawlExit.hold < 0.6f || room < need - 1.0f))
			{
				shot = TraversalCameraShot{ crawlExit.eye, playerPosition + Vector3{ 0.0f, 70.0f, 0.0f }, 65.0f, 0.0f };
			}
			else
			{
				// Back to the player's view: a slow, even turn, not a snap (the exit
				// shot can look from far to the side of where the orbit sits).
				orbit->SetReleaseBlendSeconds(levelScenario ? levelScenario->Tune("crawlExitBlendTime", 1.2f) : 1.2f);
				crawlExit = {};
			}
		}
		else if (!traversal->IsActive())
		{
			crawlExit = {};
		}
		if (!traversal->IsActive()) { SetCrawlCutaway(-1); }
		// Table smash: under the table the low hiding shot sees neither Stitch's
		// blows nor the roll out. From the moment he starts smashing until the
		// roll ends, a wider side shot frames the table, Stitch and the roll.
		const bool smashing = mode == PlayerMode::Hidden && IsOccupiedTableBeingSmashed();
		const bool rolling = mode == PlayerMode::Exiting && exitPushOut;
		bool smashView = false;
		if (!shot && !inspect && (smashing || (rolling && smashShotSet)))
		{
			if (!smashShotSet && occupiedTable >= 0)
			{
				// Frame the whole action: Stitch, the table and where the doll will roll
				// to (the same exit the break will use).
				const Vector3 table = tables[occupiedTable]->center;
				const Vector3 stitch = brain->GetPosition();
				Vector3 rollEnd = table;
				if (!TableLeaveDestination(true, rollEnd)) { rollEnd = table; }
				Vector3 middle = (stitch + table + rollEnd) / 3.0f;
				middle.y = table.y;
				// Look across the line from Stitch to the roll end, from the side with more room.
				Vector3 along{ rollEnd.x - stitch.x, 0.0f, rollEnd.z - stitch.z };
				const float span = along.Length();
				along = span > 1.0f ? along / span : Vector3{ 0.0f, 0.0f, 1.0f };
				const Vector3 origin = middle + Vector3{ 0.0f, 230.0f, 0.0f };
				const Vector3 side{ -along.z, 0.0f, along.x };
				float bestReach = -1.0f;
				Vector3 bestDirection = side;
				for (const float sign : { 1.0f, -1.0f })
				{
					const Vector3 direction = side * sign;
					const float reach = space.CameraDistance(origin, direction, 420.0f, 18.0f, tables[occupiedTable]->obstacleIndex);
					if (reach > bestReach) { bestReach = reach; bestDirection = direction; }
				}
				smashShotEye = origin + bestDirection * bestReach;
				smashShotAim = middle + Vector3{ 0.0f, 95.0f, 0.0f };
				smashShotSet = true;
			}
			// Placed clear of walls above; the camera's own wall check would stop at the table.
			if (smashShotSet) { shot = TraversalCameraShot{ smashShotEye, smashShotAim, 62.0f, 0.0f }; smashView = true; }
		}
		else if (!rolling)
		{
			smashShotSet = false;
		}
		// Hiding: blend to a shot from outside the hiding place, behind the player
		// on the view side (the side they entered), framed from the hips up.
		bool hidingShot = false;
		if (!shot && !inspect && mode == PlayerMode::Hidden && occupiedTable >= 0)
		{
			// Low, under-the-top view of the crouched player's back: the frame starts at
			// the floor (AimHeight - Distance * tan(Fov / 2) < 0), so the hips are in view.
			// The values come from the hiding place (Inspector: hiding camera fields).
			float AimHeight = 50.0f, CameraHeight = 55.0f, Distance = 135.0f, Fov = 55.0f;
			if (contentScene)
				for (const auto& b : contentScene->gameplay)
					if (b.table == occupiedTable)
					{
						AimHeight = b.item.hidingAimHeight;
						CameraHeight = b.item.hidingCameraHeight;
						Distance = b.item.hidingCameraDistance;
						Fov = b.item.hidingCameraFov;
						break;
					}
			const Vector3 center = tables[occupiedTable]->center;
			const float yaw = orbit->GetYaw() * 0.01745329252f;
			const Vector3 back{ -std::sin(yaw), 0.0f, -std::cos(yaw) };
			const Vector3 aim = center + Vector3{ 0.0f, AimHeight, 0.0f };
			const Vector3 eye = center + Vector3{ 0.0f, CameraHeight, 0.0f };
			// The hiding place's own box is ignored; walls behind it still pull the camera in.
			const float reach = space.CameraDistance(eye, back, Distance, 18.0f, tables[occupiedTable]->obstacleIndex);
			shot = TraversalCameraShot{ eye + back * reach, aim, Fov, 0.0f };
			hidingShot = true;
		}
		orbit->BlendFixed(*camera, shot ? std::optional<Vector3>{shot->position} : std::nullopt,
			shot?shot->target:playerPosition, paused ? 0.0f : deltaTime,shot?shot->fov:65.0f,(hidingShot||smashView)?nullptr:&space,shot?shot->framingHeight:0.0f);
		// Pushed against a wall, the camera can end up inside the doll: hide it
		// for this frame (the doll sets its own scale again every frame).
		characterHiddenByCamera = false;
		if (config.cameraHideCharacterDistance > 0.0f && !inspect && !playerAnimator && playerVisual)
		{
			const Vector3 eye = camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform().position;
			const Vector3 axis = { playerPosition.x, std::clamp(eye.y, playerPosition.y, playerPosition.y + config.playerHeight), playerPosition.z };
			if (PrototypeMath::Distance(eye, axis) < config.cameraHideCharacterDistance)
			{
				playerVisual->GetComponent<TransformComponent>()->SetScale({0.00001f, 0.00001f, 0.00001f});
				characterHiddenByCamera = true;
			}
		}
	}
	ApplyImpactShake(paused ? 0.0f : deltaTime);
	caughtLight->SetIntensity(mode == PlayerMode::Caught && !inspect ? 1.5f : 0.0f);
	if(!monsterPlaced){monsterObject->GetComponent<TransformComponent>()->SetScale({0.00001f,0.00001f,0.00001f});}
	caughtLight->SetRange(voxelMonster?900.0f:400.0f);
	if (levelScenario && OnlineGuest() && online->hasRemoteCamera)
	{
		camera->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(online->remoteCamera);
		camera->SetVerticalFovDegrees(online->remoteFov);
	}
}

void BabyDollApplication::ApplyFurSettings()
{
	if (playerFurShown != playerFurEnabled && playerCharacter.IsCustom())
	{
		ApplyArtFur(playerVisual, playerArtMaterials, playerFurEnabled);
		playerFurShown = playerFurEnabled;
	}
	if (stitchFurShown != stitchFurEnabled && stitchCharacter.IsCustom())
	{
		ApplyArtFur(monsterVisual, stitchArtMaterials, stitchFurEnabled);
		stitchFurShown = stitchFurEnabled;
	}
}

void BabyDollApplication::Update(const InputState& input, float deltaTime)
{
	if (!world || !std::isfinite(deltaTime) || deltaTime <= 0.0f) { return; }
	if (checkpointWriter)
	{
		const std::optional<CheckpointWriteResult> result = checkpointWriter->Poll();
		if (result && !result->cleared)
		{
			toast = result->success ? "진행을 저장했다" : "현재 진행은 유지되지만 파일에 저장하지 못했다";
			toastTime = result->success ? 2.0f : 5.0f;
			if (!result->success) { Log::Write(LogLevel::Error, "BabyDoll", toast); }
		}
		else if (result && !result->success) { Log::Write(LogLevel::Error, "BabyDoll", "Checkpoint file could not be cleared"); }
	}
	if (devCheckpointWriter)
	{
		const std::optional<CheckpointWriteResult> result = devCheckpointWriter->Poll();
		if (result && result->success) { devCheckpointsDirty = true; }
		else if (result) { Log::Write(LogLevel::Error, "BabyDoll", "Save point file could not be written"); }
	}
	const float elapsed = (std::min)(deltaTime, 0.1f);
	DWORD process = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	if (captured && process != GetCurrentProcessId() && !OnlineAutoTest())
	{
		// 온라인 참가자는 판을 멈추지 않고 마우스만 놓는다. 일시정지는 호스트가 정한다.
		if (!OnlineGuest()) { paused = true; }
		SetCaptured(false);
	}
	if (resetRequested) { ResetRun(); }
	if (!devCheckpointRequest.empty())
	{
		// 사망 복구와 같은 RestoreCheckpoint로 되돌린다. 일시정지와 리스폰 대기는 풀어 바로 움직이게 한다.
		const std::string path = std::move(devCheckpointRequest);
		devCheckpointRequest.clear();
		if (LoadCheckpoint(path)) { inspect = paused = respawnWaiting = false; }
		else { toast = "세이브 포인트를 불러오지 못했다"; toastTime = 3.0f; }
	}
	if (!devTeleportRequest.empty())
	{
		// 위치만 옮긴다. designID로 다시 찾으므로 그 사이 맵이 바뀌었으면 아무것도 하지 않는다.
		const std::string id = std::move(devTeleportRequest);
		devTeleportRequest.clear();
		if (const ContentItem* spot = levelScenario ? levelScenario->Find(id) : nullptr) { PlacePlayerAt(*spot); }
	}
	if (!devCheckpointTeleportRequest.empty())
	{
		const std::string path = std::move(devCheckpointTeleportRequest);
		devCheckpointTeleportRequest.clear();
		devCheckpointTeleportError = MoveToDevCheckpoint(path);
	}
	if (!devScenarioRequests.empty() && levelScenario)
	{
		// 대본과 같은 경로로 실행한다. flag|chase 같은 특별 처리도 같게 일어난다.
		levelScenario->runs.push_back({"dev", std::move(devScenarioRequests)});
		devScenarioRequests.clear();
	}
	if (previewCaughtRequested)
	{
		previewCaughtRequested = false;
		inspect = paused = false;
		BeginCaught();
		SetCaptured(true);
	}
	if (dropPropsRequested) { physicsProps.Reset(*world); physicsProps.SyncSpace(*world, space); dropPropsRequested = false; }
	PrototypeInputFrame frame = inputAdapter.Read(input, soloControls && !OnlineActive(), soloControls && freeMove && (!levelScenario || levelScenario->readID.empty()));
	const bool widgetMenuConsumed = HandleWidgetMenu(input, elapsed);
	if (widgetMenuConsumed) { frame.command = {}; frame.togglePause = false; }
	if (respawnWaiting) { for (const auto& event : input.GetFrameEvents()) { if (event.type == KeyEventType::Pressed) { frame.command.skip = true; frame.togglePause = false; break; } } }
	UpdateWidgetModals(input, elapsed);
	if (mapClick != MapClick::None)
	{
		frame.command.interact = mapClick == MapClick::Close;
		frame.command.interactHeld = false;
		mapClick = MapClick::None;
	}
	if (levelScenario && !OnlineActive() && levelScenario->readID.empty()) {
		if (!captured && paused) for (int foot : frame.command.feet) {
			scenarioPracticeError = foot == scenarioPracticeLast;
			if (!scenarioPracticeError) ++scenarioPracticeSteps;
			scenarioPracticeLast = foot;
		}
	}
	// v5 4.12: looking at a map freezes the game, so T / Esc close it here instead of on the sim clock.
	if (ScenarioMapPaused() && (frame.togglePause || frame.command.interact))
	{
		CloseScenarioRead();
		frame.togglePause = frame.command.interact = false;
		frame.command.interactHeld = false;
	}
	const bool mapPaused = ScenarioMapPaused();
	const bool scenarioModal=levelScenario&&!levelScenario->readID.empty();
	if(scenarioModal&&frame.togglePause){levelScenario->intents.push_back("close");frame.togglePause=false;}
	leftFootDown = frame.leftDown;
	rightFootDown = frame.rightDown;
	if (OnlineActive()) { UpdateOnline(frame, elapsed); }
	else
	{
	if (frame.togglePause && progress.stage != EscapeStage::Cleared)
	{
		// v5 4.11: once play has started, Esc opens the menu but the game keeps running.
		const bool runningScenario = levelScenario && levelScenario->time >= .1f;
		if (captured && runningScenario) { scenarioEscMenu = true; SetCaptured(false); }
		else if (captured) { paused = true; SetCaptured(false); }
		else if (scenarioEscMenu) { ResumeScenarioGuide(); }
		else if (!inspect) { paused = false; SetCaptured(true); }
	}
	if (frame.toggleDiagnostics) { ToggleDeveloperTools(); }
	// 컷신 중에는 보이지 않는 플레이어 카메라가 돌지 않게 시선 입력도 막는다(Unreal bDisableLookAtInput).
	const bool orbitInput = captured && !justCaptured && (!playerUi || playerUi->transition <= 0) && !world->IsRequestedCameraActive();
	if (!scenarioModal && player->GetMode() != PlayerMode::Caught && !traversal->UsesFixedCamera())
	{
		orbit->Look(orbitInput ? frame.command.mouseX : 0.0f, orbitInput ? frame.command.mouseY : 0.0f, elapsed, config);
		// Local play only: online, both PCs apply the same look angles.
		const bool looked = orbitInput && (frame.command.mouseX != 0.0f || frame.command.mouseY != 0.0f);
		if (!online && !paused) { orbit->Recenter(player->GetYaw(), player->GetMode() == PlayerMode::Moving && player->GetSpeed() > 50.0f, looked, elapsed, config); }
	}
	if (!paused && !inspect && !mapPaused && (captured || scenarioModal || scenarioEscMenu) && !justCaptured)
	{
		// The Esc menu does not pause, but nobody is steering while it is open.
		if (scenarioEscMenu && !captured) { frame.command = {}; }
		pending.feet.insert(pending.feet.end(), frame.command.feet.begin(), frame.command.feet.end());
			pending.interactHeld = frame.command.interactHeld;
		pending.interact = pending.interact || frame.command.interact;
		pending.pulse = pending.pulse || frame.command.pulse;
		pending.skip = pending.skip || frame.command.skip;
		pending.forward = frame.command.forward;
		pending.right = frame.command.right;
		pending.run = frame.command.run;
		accumulator += elapsed;
		while (accumulator >= FixedStep)
		{
			Simulate(pending, FixedStep);
			physicsProps.SyncSpace(*world, space);
			pending.feet.clear();
			pending.interact = pending.pulse = pending.skip = false;
			accumulator -= FixedStep;
			if (paused) { accumulator = 0.0f; break; }
		}
	}
	else { pending = {}; accumulator = 0.0f; }
	}
	if (!world || !player) { return; }
	Present(mapPaused ? 0.0f : elapsed); // a map view freezes animation too
	PresentScenarioCamera();
	UpdateWidgetHud(elapsed);
	UpdateWidgetMenus(input, elapsed);
	ApplyFurSettings();
	UpdateWidgetLevelFade(elapsed);
	// 알림은 고정 스텝 뒤 플레이어 위치로 고른다. 활성 대상과 미리보기 두 조회가 이 한 번을 같이 쓴다.
	if (interactionOverlaps) { interactionOverlaps->Synchronize(player->GetPosition()); }
	UpdateInteractionPrompt();
	// 화면 카메라가 리그 카메라가 아니면(시퀀스 카메라 컷 같은 World::PushCamera 요청) 화면과 소리가 맞게 그 카메라 위치와 방향에서 듣는다.
	// 꺼진 객체의 카메라는 게임 뷰포트가 그리지 않으므로 리그 카메라일 때처럼 듣는다.
	const CameraComponent* viewCamera = world->GetActiveCamera();
	CameraViewInfo audioView;
	if (viewCamera != nullptr && viewCamera != camera && viewCamera->IsOwnerActive() && viewCamera->GetCameraViewInfo(audioView))
	{
		listenerTransform->SetPosition(audioView.position);
		listenerTransform->SetRotationQuaternion(audioView.rotation);
	}
	else if (camera->GetCameraViewInfo(audioView))
	{
		// 듣는 위치는 플레이어 귀, 방향은 카메라다. 엔진이 World 갱신 뒤 이 객체로 World 소리의 청취자를 정한다.
		const bool lowListener = player->GetMode() == PlayerMode::Hidden || player->GetMode() == PlayerMode::Crawling;
		const Vector3 earPosition = playerObject->GetComponent<TransformComponent>()->GetPosition() + Vector3{0.0f, lowListener ? 55.0f : 105.0f, 0.0f};
		listenerTransform->SetPosition(earPosition);
		listenerTransform->SetRotationQuaternion(audioView.rotation);
	}
	if (paused || inspect || !OnlineAudioLive() || progress.stage == EscapeStage::Cleared) { audio.StopAll(); }
	UpdateContentAudio();
	toastTime = (std::max)(0.0f, toastTime - elapsed);
	justCaptured = false;
}

void BabyDollApplication::UpdateInteractionPrompt()
{
	if (!world)
	{
		interactionHighlight.Hide(InteractionPromptHighlightOwner);
		return;
	}
	InteractionPromptState state;
	std::optional<ObjectID> highlightRoot;
	InteractionHighlightStyle highlightStyle = InteractionHighlightStyle::Active;
	const bool soloUse = soloControls && !OnlineActive();
	const Key useKey = inputAdapter.Use(soloUse);
	state.interactKey = useKey;
	state.useItemKey = useKey;
	// 키를 고른 규칙과 같다: 혼자 하기 키면 Solo, 아니면 협동 P1 키(T).
	state.actor = soloUse ? InteractionPromptState::Actor::Solo : InteractionPromptState::Actor::P1;
	// 게임 진행 중에만 보인다. 메뉴(일시정지), 모델 미리보기, 대피도, 읽기·미니게임 창, 연출 중에는 숨긴다.
	// 연출 중 HUD 숨김(시작 연출·라디오 접근 연출 포함, 맵 수치로 끌 수 있음)과, 어떤 경로로 틀었든 시퀀스가 화면 카메라를 잡은 동안(컷신)에도 숨긴다.
	const bool scenarioOverlay = (levelScenario &&
		(!levelScenario->readID.empty() || !levelScenario->mini.mode.empty() || levelScenario->cut > 0.0f)) ||
		world->IsRequestedCameraActive() || cinematicHide.Hiding();
	const bool gameplay = player && inventory && traversal && !paused && !inspect && !scenarioOverlay &&
		progress.stage != EscapeStage::Cleared && player->GetMode() != PlayerMode::Caught;
	// 아트 모양(2026-12-16): 누른 순간 눌린 키캡을 보이는 초와 그동안 커지는 비율은 맵 수치다.
	state.gameplay = gameplay;
	state.time = gameTime;
	state.pressSeconds = levelScenario ? levelScenario->Tune("interactPressSeconds", 0.1f) : 0.1f;
	state.pressGrow = levelScenario ? levelScenario->Tune("interactPressGrow", 0.18f) : 0.18f;
	if (gameplay)
	{
		InteractionTarget target = SelectInteraction();
		// UI 기획서 v2 14장: 사용 범위(상호작용 박스 = 물체 가장자리 + 150 cm) 안 = 흰 키 + 행동 이름,
		// 표시 반경(interactShowRadius 400) 안 = 대상 위 흰 점만, 잠김 = 키 없이 회색 사유.
		// 범위 밖에서 키를 보여 주면 눌러도 안 되는 이유를 알 수 없으므로 키·글자는 쓸 수 있을 때만 띄운다.
		bool active = target.kind != InteractionKind::None;
		if (!active) { target = SelectInteractionPreview(); }
		bool locked = false;
		state.interact = target.kind != InteractionKind::None;
		state.interactAction = InteractionActionLabel(target, locked);
		// 빈 문구 = 플레이어가 쓸 일이 없는 대상(바리케이드, 끝난 장치). 흰 점도 외곽선도 띄우지 않는다.
		if (state.interact && state.interactAction.empty()) { state.interact = false; active = false; }
		state.interactPreview = !active;
		state.interactActive = active && !locked;
		if (state.interactActive && InteractionNeedsHold(target)) { state.hold = true; state.interactSubAction = "누르고 있기"; }
		state.boxStyle = levelScenario && levelScenario->Tune("interactPromptBox", 0.0f) > 0.5f;
		if (state.interact && camera)
			if (const auto anchor = InteractionAnchor(target)) { state.interactAnchor = BabyDoll::ProjectToHud(*camera, *anchor, interactionPrompt.CanvasSize()); }
		const float deniedAge=gameTime-lockedFeedbackStart;
		state.shakeOffset=lockedFeedback&&deniedAge>=0&&deniedAge<.15f?4*std::sin(deniedAge*120)*(1-deniedAge/.15f):0;
		const bool sameTarget = target.kind == promptActiveTarget.kind && target.index == promptActiveTarget.index;
		if (state.interactActive && !sameTarget)
		{
			// 활성이 되는 순간: 0.1초(interactPopTime) 커졌다 돌아오고 '틱' 소리를 낸다.
			promptPopStart = gameTime;
			audio.Play("ui_tick", player->GetPosition());
		}
		promptActiveTarget = state.interactActive ? target : InteractionTarget{};
		const float popTime = levelScenario ? levelScenario->Tune("interactPopTime", 0.1f) : 0.1f;
		const float popT = popTime > 0.0f ? (gameTime - promptPopStart) / popTime : 1.0f;
		state.interactScale = state.interactActive && popT >= 0.0f && popT < 1.0f ? 1.0f + 0.18f * std::sin(popT * 3.14159265f) : 1.0f;
		if (levelScenario && levelScenario->cargoRead > 0) state.holdProgress = levelScenario->cargoRead / levelScenario->Tune("cargoReadSeconds", 1);
		else if (player->GetMode() == PlayerMode::Hidden && pending.interactHeld)
		{
			// 16장: 숨는 동안 캐릭터 오른쪽 위에 "숨는 중 / 떼면 나옴" + 키 둘레를 도는 점.
			state.interact = true; state.interactPreview = false; state.interactActive = true;
			state.interactAction = "숨는 중"; state.interactSubAction = "떼면 나옴";
			state.hold = state.holding = true; state.holdTime = gameTime;
			state.interactAnchor = camera ? BabyDoll::ProjectToHud(*camera, player->GetPosition() + Vector3{0.0f, 110.0f, 0.0f}, interactionPrompt.CanvasSize()) : std::nullopt;
		}
		// 아이템 사용은 대상이 없을 때 같은 키로 일어난다(UseHand). 키가 같으면 대상이 있을 때는 상호작용만 안내한다.
		// 범위 밖 흰 점(미리보기)은 키를 눌러도 상호작용이 일어나지 않으므로, 걸어가며 물체 근처를 지나도
		// 아이템을 든 동안 내려놓기 안내를 계속 띄운다. 키 줄(쓸 수 있음·잠김)이 뜬 대상이 있을 때만 숨긴다.
		state.useItem = inventory->Get(1) != 0 && player->GetMode() == PlayerMode::Moving && !traversal->IsActive() &&
			(!state.interact || state.interactPreview || state.useItemKey != state.interactKey);
		// 안내 UI만으로는 어느 물체에 작동하는지 알 수 없어서, 안내가 가리키는 대상에 같은 상태 색으로 외곽선을 두른다.
		// 외곽선은 사용 범위 안(활성·잠김)에서만 두른다. 범위 밖은 흰 점만 보여 "아직 닿지 않음"과 구분한다.
		if (active && state.interact) { highlightRoot = FindInteractionRoot(target); }
		highlightStyle = locked ? InteractionHighlightStyle::Locked : InteractionHighlightStyle::Active;
	}
	interactionPrompt.Update(GetWidgetWorld(), state);
	// 안내가 숨는 상황(일시정지, 지도, 연출, 잡힘 등)이나 대상이 없으면 외곽선도 끈다.
	if (highlightRoot) { interactionHighlight.Show(InteractionPromptHighlightOwner, *highlightRoot, highlightStyle); }
	else { interactionHighlight.Hide(InteractionPromptHighlightOwner); }
	interactionHighlight.Apply(*world);
}

std::optional<ObjectID> BabyDollApplication::FindInteractionRoot(const InteractionTarget& target) const
{
	if (!contentScene || target.index < 0) { return std::nullopt; }
	const std::vector<ContentGameplayBinding>& gameplay = contentScene->gameplay;
	switch (target.kind)
	{
	case InteractionKind::Authored:
		if (target.index >= static_cast<int>(gameplay.size())) { return std::nullopt; }
		return gameplay[target.index].root;
	case InteractionKind::Table:
		for (const ContentGameplayBinding& binding : gameplay)
		{
			if (binding.table == target.index) { return binding.root; }
		}
		return std::nullopt;
	case InteractionKind::Traversal:
		for (const ContentGameplayBinding& binding : gameplay)
		{
			if (binding.traversal == target.index) { return binding.root; }
		}
		return std::nullopt;
	default:
		return std::nullopt;
	}
}

std::optional<Vector3> BabyDollApplication::InteractionAnchor(const InteractionTarget& target) const
{
	if (!player) { return std::nullopt; }
	const Vector3 position = player->GetPosition();
	switch (target.kind)
	{
	case InteractionKind::Authored:
	{
		if (!contentScene || target.index < 0 || target.index >= static_cast<int>(contentScene->gameplay.size())) { return std::nullopt; }
		// 배치된 몸체의 가운데. 문처럼 큰 물체도 안내가 물체 위에 붙는다.
		const ContentItem& item = contentScene->gameplay[target.index].item;
		return item.transform.ToMatrix().TransformPoint(item.collisionOffset);
	}
	case InteractionKind::Table:
	{
		if (target.index < 0 || target.index >= static_cast<int>(tables.size()) || !tables[target.index]) { return std::nullopt; }
		const auto* table = tables[target.index];
		return (table->authored && table->entrySideOnly ? table->interactionPosition : table->center) + Vector3{0.0f, 60.0f, 0.0f};
	}
	case InteractionKind::Traversal:
	{
		if (!traversal || target.index < 0 || target.index >= static_cast<int>(traversal->links.size())) { return std::nullopt; }
		const auto& link = traversal->links[target.index];
		const Vector3 mouth = PrototypeMath::Distance(position, link.start) < PrototypeMath::Distance(position, link.end) ? link.start : link.end;
		return mouth + Vector3{0.0f, 60.0f, 0.0f};
	}
	case InteractionKind::BrassKey: return layout.keyPosition;
	case InteractionKind::SilverKey: return silverKeyPosition;
	case InteractionKind::Gate: return layout.ClosestDoorPoint(position) + Vector3{0.0f, 120.0f, 0.0f};
	default: return std::nullopt;
	}
}

void BabyDollApplication::ApplyCameraEffects()
{
	if (!world || !camera || !player) { return; }
	// Main layer uses the room lights. Default environment IBL otherwise lights the room even with all lamps off.
	Hakko::DataHub::SetLayerEnvIntensity(inspect ? 0.65f : 0.0f);
	constexpr const char* ChaseViewShader = "Game/Content/BabyDoll/Shaders/ChaseView_PS.hlsl";
	std::string shader;
	std::vector<float> parameters;
	if (!inspect && player->GetMode() == PlayerMode::Caught)
	{
		shader = ChaseViewShader;
		parameters = { 0.0f, 0.82f * PrototypeMath::Response(15.0f, caughtTime), 0.0f };
	}
	else if (!inspect && progress.stage != EscapeStage::Cleared && chaseViewWeight > 0.005f)
	{
		shader = ChaseViewShader;
		parameters = { 0.055f * chaseViewWeight, 0.76f * chaseViewWeight, std::floor(gameTime * 24.0f) };
	}
	if (!inspect && soundRing && playerUi && !StartScreenOpen())
	{
		const auto pose = soundRing->GetComponent<TransformComponent>()->GetWorldTransform();
		const auto &material = soundRingMaterials[(std::clamp)(soundRingFoot, 0, 1)];
		CameraViewInfo view;
		if (material && camera->GetCameraViewInfo(view))
			AppendSoundRingOcclusion(shader, parameters, view, pose.position, pose.scale.x * 100.f,
				material->parameters.baseColor, material->parameters.baseColorAlpha,
				playerUi->soundRingOcclusion);
	}
	(void)camera->SetPostProcessShaderPath(shader);
	(void)camera->SetPostProcessParameters(parameters);
}

void BabyDollApplication::Shutdown() noexcept
{
	if (world) { world->UnsubscribeOpenLevelFailed(std::exchange(openLevelFailedSubscription, 0)); }
	scenarioStitches.reset();
	scenarioOverlaps.reset();
	interactionOverlaps.reset();
	ReleaseScenarioUi();
	online.reset();
	StopContentAudio();
	if(contentScene) { contentScene->bases.clear();contentScene->gameplay.clear();contentScene->runtimeRoots.clear(); }
	scenarioVisualItems.clear();
	authoringRoots.clear();contentBuildObjects.clear();doorEnabled=monsterPlaced=exitGoalEnabled=true;brassKeyEnabled=silverKeyEnabled=true;silverKeyPosition={1200,640,1200};deletedTables.assign(2,false);deletedLamps.clear();space=GameplaySpace{};
	physicsProps = {};
	if (checkpointWriter) { checkpointWriter->Shutdown(); checkpointWriter.reset(); }
	if (devCheckpointWriter) { devCheckpointWriter->Shutdown(); devCheckpointWriter.reset(); }
	audio.Shutdown();
	if (AudioSystem* worldAudio = world ? world->GetAudioSystem() : nullptr) { worldAudio->SetMasterVolume(masterVolumeBeforePlay); }
	if (rearView) { rearView->Clear(); }
	rearView = nullptr;
	caughtCamera = nullptr;
	doll = nullptr;
	playerAnimator = nullptr;
	playerHandAnchor = nullptr;
	playerAnimationRole = stitchAnimationRole = {};
	creatureAnimationTarget = nullptr;
	traversal=nullptr; inventory=nullptr; objectSounds=nullptr; exitDoor=nullptr; stitchVisual=nullptr; stitchVisualObject=nullptr;
	doorVisual = keyVisual = secondKeyVisual = escapeVisual = nullptr;
	caughtLight = nullptr;
	playerFillLight = nullptr;
	lamps.clear();
	lampRooms.clear();
	player = nullptr;
	heart = nullptr;
	hearing = nullptr;
	brain = nullptr;
	orbit = nullptr;
	animator = nullptr;
	camera = nullptr;
	listenerTransform = nullptr;
	tables.assign(2,nullptr);tableVisuals.assign(2,nullptr);
	// 빌린 Play World는 앱보다 오래 살 수 있으므로 위젯을 그 층에서 먼저 뺀다.
	interactionPrompt.Detach();
	minigameScreens.Hide();
	mapView.Hide();
	readImageView.Hide();
	menuScreens.Hide();
	footTurnScreen.Hide();
	tutorialScreen.Hide();
	rearCamScreen.Hide();
	if (playerUi) { playerUi->game.root.Detach(); playerUi->modal.root.Detach(); playerUi->levelFade.Detach(); playerUi.reset(); }
	// 빌린 Play World는 앱보다 오래 살 수 있으므로 메시에 남긴 외곽선 색을 지운다.
	if (world) { interactionHighlight.HideAll(); interactionHighlight.Apply(*world); }
	world.reset();
	monsterModel.reset();
	ringModel.reset();
	boxModel.reset();
}





// Sound rows authored on placed objects (ObjectSoundEventComponent children):
// event rows override Config/ObjectSounds.json for that object, Loop rows are
// played by UpdateAuthoredSoundLoops while their condition holds.
void BabyDollApplication::CollectAuthoredSounds()
{
	objectSounds->instanceRules.clear();
	soundLoops.clear();
	if (!contentScene) { return; }
	for (const auto& [itemID, objectID] : contentScene->placedRoots)
		for (const auto* row : ObjectSoundAuthoring::Rows(world->FindGameObject(objectID)))
		{
			if (row->IsLoop()) { soundLoops.push_back({row->GetGameObject()->GetObjectID(), objectID}); }
			else { objectSounds->instanceRules[itemID].push_back(row->Rule()); }
		}
}

bool BabyDollApplication::HasAuthoredLoop(std::string_view cue) const
{
	for (const auto& loop : soundLoops)
		if (const auto* object = world->FindGameObject(loop.row))
			if (const auto* row = object->GetComponent<ObjectSoundEventComponent>(); row && row->sfxID == cue) { return true; }
	return false;
}

void BabyDollApplication::UpdateAuthoredSoundLoops(bool live)
{
	for (const auto& loop : soundLoops)
	{
		const auto* object = world->FindGameObject(loop.row);
		const auto* owner = world->FindGameObject(loop.owner);
		const auto* row = object ? object->GetComponent<ObjectSoundEventComponent>() : nullptr;
		if (!row || !owner) { continue; }
		const bool on = live && row->enabled && (row->condition.empty() || ScenarioCondition(row->condition));
		audio.UpdateLoop(row->sfxID, object->GetComponent<TransformComponent>()->GetWorldTransform().position, on,
			row->volume, row->wav, object->GetObjectID().ToString());
	}
}
