#include "LevelScenarioInteraction.h"
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
#include "ContentSceneState.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "PlayerMoveComponent.h"
#include "OrbitCameraComponent.h"
#include "StitchVisualComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "Paths.h"
#include "InteractionAssist.h"
#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include <rapidjson/document.h>
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>
#include <fstream>
#include <iterator>
#include <imgui.h>

bool BabyDollV4::Load()
{
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/PrototypeV4.json", path)) { return false; }
	std::ifstream input(path);
	const std::string text((std::istreambuf_iterator<char>(input)), {});
	rapidjson::Document document;
	document.Parse(text.c_str());
	if (document.HasParseError() || !document.IsObject()) { return false; }
	struct Value { const char* name; float* value; float minimum, maximum; };
	const Value values[]{
		{"basementDepth", &basementDepth, 400, 2000},
		{"lureRadius", &lureRadius, 0, 10000}, {"lureDuration", &lureDuration, .1f, 60},
		{"lureWalkSpeed", &lureWalkSpeed, 0, 500}, {"lureBreakDistance", &lureBreakDistance, 1, 500},
		{"normalDoorBreakCount", &normalDoorBreakCount, 1, 100}, {"reinforcedDoorBreakCount", &reinforcedDoorBreakCount, 1, 100},
		{"doorKnockInterval", &doorKnockInterval, .1f, 10}, {"doorOpenTimePatrol", &doorOpenTimePatrol, .1f, 10}, {"assistDeathCount", &assistDeathCount, 1, 100},
		{"assistIgnoreCount", &assistIgnoreCount, 1, 100}, {"assistWrongSoundScale", &assistWrongSoundScale, 0, 1}};
	for (const Value& value : values)
	{
		if (!document.HasMember(value.name) || !document[value.name].IsNumber()) { return false; }
		const float number = document[value.name].GetFloat();
		if (!std::isfinite(number) || number < value.minimum || number > value.maximum) { return false; }
		*value.value = number;
	}
	if (!document.HasMember("assistMode") || !document["assistMode"].IsInt()) { return false; }
	assistMode = document["assistMode"].GetInt();
	return assistMode >= 1 && assistMode <= 3;
}

bool BabyDollApplication::InitializeV4()
{
	v4 = std::make_unique<BabyDollV4>();
	if (!v4->Load()) { return false; }
	config.floorHeights = {-v4->basementDepth, 0};
	config.lureDuration = v4->lureDuration;
	config.lureDistance = v4->lureWalkSpeed * v4->lureDuration;
	v4->starts = {Vector3{1850, -v4->basementDepth, 1100}, Vector3{0, 0, 850}};
	for (int floor = 0; floor < 2; ++floor)
	{
		std::vector<Vector3> route;
		for (const ContentItem& item : contentScene->document.items)
		{
			if (!item.enabled) { continue; }
			if (item.kind == ContentKind::MonsterStart && config.FloorAt(item.transform.position.y) == floor) { v4->starts[floor] = item.transform.position; }
			if (item.kind == ContentKind::Patrol && config.FloorAt(item.transform.position.y) == floor) { route.push_back(item.transform.position); }
		}
		GameObject* object = world->CreateGameObject(floor ? "1F Stitches AI" : "B1F Stitches AI", {});
		if (!object) { return false; }
		v4->monsters[floor] = static_cast<StitchBrainComponent*>(object->AddComponent(std::make_unique<StitchBrainComponent>()));
		v4->monsters[floor]->SetPatrolRoute(std::move(route));
		v4->monsters[floor]->Reset(v4->starts[floor]);
	}
	v4->activeFloor = config.FloorAt(player->GetPosition().y);
	brain = v4->monsters[v4->activeFloor];
	previousMonsterPosition = brain->GetPosition();
	v4->otherVisualRoot = world->CreateGameObject("Other floor Stitches", {});
	if (!v4->otherVisualRoot) { return false; }
	v4->otherVisual = static_cast<StitchVisualComponent*>(v4->otherVisualRoot->AddComponent(std::make_unique<StitchVisualComponent>()));
	if (!v4->otherVisual->Initialize(boxModel)) { return false; }
	// A graybox shutter; final placement/animation remains a level-design decision.
	v4->shutter = Box("B1F fire shutter", {1500, -v4->basementDepth + 300, -1000}, {340, 600, 35}, {.3f, .32f, .36f}, nullptr, false);
	if (!v4->shutter) { return false; }
	v4->shutterObstacle = space.obstacles.size();
	space.obstacles.push_back({{1330, -v4->basementDepth, -1018}, {1670, 30, -982}, false});
	for (const ContentItem& item : contentScene->document.items)
	{
		const bool partition = item.soundPassThrough;
		if (!partition) { continue; }
		for (PrototypeObstacle& obstacle : space.obstacles)
		{
			const Vector3 center = (obstacle.minimum + obstacle.maximum) * .5f;
			if ((center - item.transform.ToMatrix().TransformPoint(item.collisionOffset)).Length() < 1) { obstacle.blocksSound = false; }
		}
		const auto binding = contentScene->bases.find(item.templateSource.empty() ? item.source : item.templateSource);
		if (binding != contentScene->bases.end())
		{
			for (const ContentObstacleBinding& obstacle : binding->second.obstacles)
			{
				if (obstacle.index < space.obstacles.size()) { space.obstacles[obstacle.index].blocksSound = false; }
			}
		}
	}
	v4->assistVisualRoot = Box("A assist chick cap", {0, 145, 0}, {58, 20, 50}, {1, .8f, .12f}, playerVisual, false);
	if (!v4->assistVisualRoot) { return false; }
	Box("Cap comb", {0, 70, 0}, {12, 14, 28}, {1, .15f, .1f}, v4->assistVisualRoot, false);
	hearing->SetV4Space(&space);
	SaveV4Checkpoint();
	return true;
}

void BabyDollApplication::StepV4(float dt)
{
	if (!v4) { return; }
	v4->knocking = false;
	int floor = config.FloorAt(player->GetPosition().y);
	if (v4->shutterClosed && floor == 1) { player->Teleport({1500, -v4->basementDepth, -1150}); floor = 0; }
	if (v4->activeFloor != floor)
	{
		v4->activeFloor = floor;
		brain = v4->monsters[floor];
		previousMonsterPosition = brain->GetPosition();
		previousMonsterYaw = brain->GetYaw();
	}
	if (!v4->shutterClosed && player->GetPosition().y <= -v4->basementDepth + 5 && player->GetPosition().z < -1040)
	{
		v4->shutterClosed = true;
		space.obstacles[v4->shutterObstacle].enabled = true;
		if (v4->monsters[1]) { world->DestroyGameObject(v4->monsters[1]->GetGameObject()); v4->monsters[1] = nullptr; }
		toast = "The fire shutter closed behind you.";
		toastTime = 3;
		// Prototype policy: capture after the descent so a death never strands the player above a closed shutter.
		SaveCheckpoint(false);
	}
	StitchBrainComponent* other = v4->monsters[1 - floor];
	if (other && aiEnabled)
	{
		StitchObservation observation;
		observation.playerPosition = player->GetPosition(); observation.playerFloor = floor;
		other->Step(observation, dt, config, space);
	}
	if (v4->assistAuto && deaths >= v4->assistDeathCount) { v4->assistEnabled = true; }
	for (ContentGameplayBinding& binding : contentScene->gameplay)
	{
		if (binding.item.behavior != ContentBehavior::Lure || binding.destroyed || binding.lureRemaining <= 0) { continue; }
		if (config.FloorAt(binding.lurePosition.y) == floor && PrototypeMath::Distance(brain->GetPosition(), binding.lurePosition) <= v4->lureBreakDistance && aiEnabled)
		{
			binding.destroyed = true; binding.lureRemaining = 0;
			objectSounds->Trigger(binding.item.id, "pot", "Break", binding.lurePosition);
			continue;
		}
		hearing->Emit(binding.lurePosition, v4->lureRadius, SoundKind::Lure, false, config.FloorAt(binding.lurePosition.y), false, false, 1000, StitchState::Suspicious);
	}
}

void BabyDollApplication::PresentV4(float dt)
{
	if (v4->assistVisualRoot)
	{
		v4->assistVisualRoot->GetComponent<TransformComponent>()->SetScale(v4->assistEnabled && v4->assistMode == 1 ? Vector3{.58f, .2f, .5f} : Vector3{.00001f, .00001f, .00001f});
	}
	if (v4->otherVisualRoot)
	{
		StitchBrainComponent* other = v4->monsters[1 - v4->activeFloor];
		TransformComponent* transform = v4->otherVisualRoot->GetComponent<TransformComponent>();
		transform->SetScale(other ? Vector3{1, 1, 1} : Vector3{.00001f, .00001f, .00001f});
		if (other)
		{
			transform->SetPosition(other->GetPosition()); transform->SetRotation({0, other->GetYaw(), 0});
			v4->otherVisual->Present(other->GetState(), other->GetAction(), 10000, other->GetSpeed(), dt);
		}
	}
	v4->shutter->GetComponent<TransformComponent>()->SetScale(v4->shutterClosed ? Vector3{3.4f, 6, .35f} : Vector3{.00001f, .00001f, .00001f});
}

bool BabyDollApplication::DropV4Item(const Vector3& position, bool activate)
{
	if (!v4 || inventory->Get(1) == 0) { return false; }
	for (ContentGameplayBinding& binding : contentScene->gameplay)
	{
		if (!binding.acquired || binding.destroyed || !inventory->Holds(binding.item.keyID)) { continue; }
		Vector3 destination = position;
		const auto support = space.GroundHeight(destination, player->GetPosition().y);
		destination.y = support.value_or(player->GetPosition().y) + 20;
		if (!space.IsFree(destination, 15, 30)) { destination = player->GetPosition() + Vector3{0, 20, 0}; }
		binding.item.transform.position = destination;
		binding.acquired = false;
		binding.lureRemaining = 0;
		if (binding.item.behavior == ContentBehavior::Lure && activate)
		{
			binding.lurePosition = destination - Vector3{0, 20, 0};
			binding.lureDirection = PrototypeMath::Direction(orbit->GetYaw());
			binding.lureRemaining = v4->lureDuration;
			binding.acquired = true;
		}
		if (GameObject* object = world->FindGameObject(binding.root)) { object->SetParent(nullptr); }
		inventory->Consume(); StepContentGameplay(0); return true;
	}
	return false;
}

bool BabyDollApplication::UseV4Door(DoorComponent& door, float dt)
{
	if (door.IsPassable()) { v4->doorTimers.erase(&door); v4->doorKnocks.erase(&door); return false; }
	if (door.state.targetOpen) { return true; }
	// v5 5.1.3 (2008): a keycard door the player never unlocked is a wall.
	if (!door.MonsterCanBreak()) { return false; }
	const bool patrol = brain->GetState() == StitchState::Patrol;
	v4->knocking = !patrol;
	float& elapsed = v4->doorTimers[&door];
	elapsed += dt;
	if (patrol)
	{
		// Patrol stops and opens slowly (DoorOpenTimePatrol, design check pending).
		if (elapsed >= v4->doorOpenTimePatrol)
		{
			door.OpenForMonster(false);
			objectSounds->Trigger("v4-door", "door", "Open", door.position);
		}
		return true;
	}
	// Suspicious or chasing: one knock per interval until the door breaks (no knock-then-open).
	const int knocks = static_cast<int>(elapsed / v4->doorKnockInterval);
	if (knocks > v4->doorKnocks[&door])
	{
		v4->doorKnocks[&door] = knocks;
		PlayReplicatedCue("door_knock", door.position);
		if (door.Knock(door.BreakKnocks(static_cast<int>(v4->normalDoorBreakCount), static_cast<int>(v4->reinforcedDoorBreakCount))))
		{
			PlayReplicatedCue("table_break", door.position);
			if (contentScene) { for (auto& binding : contentScene->gameplay) { if (binding.door == &door) { binding.destroyed = true; } } }
		}
	}
	return true;
}

BabyDollApplication::InteractionTarget BabyDollApplication::SelectV4Interaction(float previewRange) const
{
	InteractionTarget selected;
	if (player->GetMode() != PlayerMode::Moving) { return selected; }
	if(interactionOverlaps)interactionOverlaps->Synchronize(player->GetPosition());
	// With a sound toy in hand the use key places it in front of the player.
	// Another target takes the key only when aimed at directly; looking down
	// leaves only low passages (to crawl through while carrying it).
	bool placeLure = false;
	if (levelScenario && inventory->Get(1))
		for (const auto& b : contentScene->gameplay)
			if (b.item.behavior == ContentBehavior::Lure && b.acquired && inventory->Holds(b.item.keyID)) placeLure = true;
	const Matrix4x4 matrix = camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix();
	const Vector3 eye = matrix.TransformPoint({});
	Vector3 direction = matrix.TransformPoint({0, 0, 1}) - eye;
	direction = direction / (std::max)(direction.Length(), .001f);
	float best = -10;
	const auto consider = [&](InteractionKind kind, int index, Vector3 point, float range, std::optional<std::size_t> ownObstacle = {})
	{
		if (levelScenario) {
			const ContentGameplayBinding* placed = nullptr;
			for(const auto& b:contentScene->gameplay)
				if((kind==InteractionKind::Authored && &b==&contentScene->gameplay[index]) ||
				   (kind==InteractionKind::Table && b.table==index) ||
				   (kind==InteractionKind::Traversal && b.traversal==index)) { placed=&b;break; }
			const bool inBox=placed && (interactionOverlaps?interactionOverlaps->Contains(placed->item.id):InteractionVolumes::Contains(placed->item,player->GetPosition()));
			if(!inBox && previewRange<=0)return;
			if(inBox && previewRange>0)return;
			range = (std::max)(range, previewRange);
			const auto score = InteractionAssist::Score(space, player->GetPosition(),
				direction, point, range,
				levelScenario->Tune("interactionFacingAngle", 45.f), ownObstacle,eye,config.playerHeight,inBox);
			const auto ray=point-eye;
			const float cameraAim=ray.Length()>.01f ? direction.Dot(ray/ray.Length()) : 1.f;
			if (placeLure && kind==InteractionKind::Authored && placed && !placed->door) return;
			const bool underfoot=kind==InteractionKind::Traversal && PrototypeMath::Distance(point,player->GetPosition()+Vector3{0,60,0})<35;
			float priority = 0;
            if (kind==InteractionKind::Authored && levelScenario->chapter==2 &&
                ScenarioInteraction::Evaluate(*levelScenario,contentScene->gameplay[index].item,ScenarioCondition(contentScene->gameplay[index].item.activationCondition))==ScenarioInteraction::Status::Ready) priority=.06f;
            // Facing inside the zone decides; crosshair aim only breaks near ties.
            const float sticky=previewRange<=0 && interactionLatch.kind==kind && interactionLatch.index==index ? .04f:0;
            const float rank=score ? *score+.15f*cameraAim-(underfoot?.06f:0.f)+priority+sticky : -2.f;
			if (score && rank > best) { best = rank; selected = {kind,index}; }
			return;
		}
		if (std::abs(point.y - player->GetPosition().y) > 200 || PrototypeMath::Distance(point, player->GetPosition()) > range) { return; }
		const Vector3 ray = point - eye;
		const float distance = ray.Length();
		if (distance < .01f) { return; }
		const float score = direction.Dot(ray / distance);
		if (score < .85f || score <= best) { return; }
		// Target surface is allowed; intervening geometry is not.
		if (space.CameraDistance(eye, ray / distance, distance, 0) < distance - 100) { return; }
		best = score; selected = {kind, index};
	};
	for (std::size_t i = 0; i < tables.size(); ++i)
	{
		if (deletedTables[i] || tables[i]->IsBroken()) { continue; }
		const auto* table=tables[i];
		if(levelScenario&&!table->AllowsEntryFrom(player->GetPosition()))continue;
		consider(InteractionKind::Table, static_cast<int>(i), levelScenario&&table->authored&&table->entrySideOnly?table->interactionPosition+Vector3{0,60,0}:table->center + Vector3{0, 80, 0}, levelScenario&&table->authored?table->interactionRadius:300, table->obstacleIndex);
	}
	for (std::size_t i = 0; i < traversal->links.size(); ++i)
	{
		const TraversalLink& link = traversal->links[i];
		if (link.kind != TraversalKind::Crawl) { continue; }
		if(levelScenario&&!traversal->CanBegin(static_cast<int>(i),*player,config,&space))continue;
		if (levelScenario)
		{
			const ContentItem* placement=nullptr;
			for(const auto& b:contentScene->gameplay)if(b.traversal==static_cast<int>(i)){placement=&b.item;break;}
			if(previewRange>0){const auto target=PrototypeMath::Distance(player->GetPosition(),link.start)<PrototypeMath::Distance(player->GetPosition(),link.end)?link.start:link.end;consider(InteractionKind::Traversal,static_cast<int>(i),target+Vector3{0,60,0},previewRange);continue;}
			if(placement&&InteractionVolumes::IsExplicit(*placement)&&!InteractionVolumes::Contains(*placement,player->GetPosition()))continue;
			// The opening's entry box + the view looking into the passage.
			// No sight ray: the cabinet itself would hide its own opening up close.
			const bool explicitBox=placement&&InteractionVolumes::IsExplicit(*placement);
			const CrawlEntryZone zone{explicitBox?100000.f:levelScenario->Tune("interactionZoneDepth", levelScenario->Tune("crawlZoneDepth", 150.f)), explicitBox?100000.f:levelScenario->Tune("crawlZoneInside", 40.f),
				explicitBox?100000.f:levelScenario->Tune("crawlZoneHalfWidth", 50.f), explicitBox?100000.f:100.f, levelScenario->Tune("crawlZoneAngle", 55.f)};
			const auto facing = traversal->EntryZoneFacing(static_cast<int>(i), player->GetPosition(), direction, zone);
			if (!facing) { continue; }
			// Same scale as a facing item (score + .15 aim): what the view points at
			// more directly wins, e.g. a hiding cabinet right beside the opening.
			const float rank = 1.17f * *facing;
			const float sticky=previewRange<=0&&interactionLatch.kind==InteractionKind::Traversal&&interactionLatch.index==static_cast<int>(i)?.04f:0;
			if (rank+sticky > best) { best = rank+sticky; selected = {InteractionKind::Traversal, static_cast<int>(i)}; }
			continue;
		}
		const Vector3 target = PrototypeMath::Distance(player->GetPosition(), link.start) < PrototypeMath::Distance(player->GetPosition(), link.end) ? link.start : link.end;
		consider(InteractionKind::Traversal, static_cast<int>(i), target + Vector3{0, 60, 0}, link.width);
	}
	// Low passages remain usable while carrying bait, including when viewed
	// from directly above. Elsewhere a downward view deliberately places it.
	// A held item yields only to doors, hiding places and passage mouths.
	for (std::size_t i = 0; i < contentScene->gameplay.size(); ++i)
	{
		if(!contentScene->gameplay[i].item.enabled)continue;
		const ContentGameplayBinding& binding = contentScene->gameplay[i];
		if (binding.acquired || binding.destroyed) { continue; }
		if (binding.item.behavior != ContentBehavior::Key && binding.item.behavior != ContentBehavior::Lure && binding.item.behavior != ContentBehavior::Door && binding.item.behavior != ContentBehavior::EvacuationMap && binding.item.behavior != ContentBehavior::Mechanism) { continue; }
		if (ContentInteractionDelegated(*contentScene, binding)) { continue; } // e.g. a card-reader door: only the reader
		// The staff room door works only through its inner card reader from inside.
		if (levelScenario && binding.item.role == "staffDoor")
			if (const ContentItem* room = levelScenario->Find("staff.room"); room && ScenarioContains(*room, player->GetPosition())) { continue; }
		consider(InteractionKind::Authored, static_cast<int>(i), ContentInteractionPoint(binding, player->GetPosition()), binding.item.interactionRadius, binding.obstacle);
	}
	if (doorEnabled) { consider(InteractionKind::Gate, 3, layout.ClosestDoorPoint(player->GetPosition()) + Vector3{0, 120, 0}, layout.interactionDistance); }
	if(previewRange<=0)interactionLatch=selected;
	return selected;
}

void BabyDollApplication::DrawV4Settings()
{
	if (!v4) { return; }
	ImGui::SeparatorText("BabyDoll v4");
	if (ImGui::Checkbox("Assist enabled", &v4->assistEnabled)) { v4->assistAuto = v4->assistEnabled; }
	int mode = v4->assistMode - 1;
	if (ImGui::Combo("Assist mode", &mode, "A - Ignore mistakes\0B - Interaction sounds only\0C - Reduce mistake radius\0")) { v4->assistMode = mode + 1; }
	ImGui::Checkbox("Pause while reading map", &v4MapViewPause);
	ImGui::Text("Deaths %d / %.0f | %s", deaths, v4->assistDeathCount, v4->shutterClosed ? "B1F shutter closed" : "1F / B1F");
	if (ImGui::Button("1F stair landing")) { TeleportForTest({1500, 0, 420}); }
	if (ImGui::Button("B1F arrival")) { TeleportForTest({1500, -v4->basementDepth, -1150}); }
}

void BabyDollApplication::SaveV4Checkpoint()
{
	checkpoint.v4State = CaptureV4State();
}

std::string BabyDollApplication::CaptureV4State() const
{
	if (!v4) { return {}; }
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("shutter"); writer.Bool(v4->shutterClosed);
	writer.Key("deaths"); writer.Int(deaths);
	writer.Key("ignored"); writer.Int(v4->ignoredMistakes);
	writer.Key("monsters"); writer.StartArray();
	for (StitchBrainComponent* monster : v4->monsters)
	{
		if (!monster) { writer.Null(); continue; }
		const StitchSnapshot snapshot = monster->Capture();
		const AgentMovement::Motion motion = snapshot.movement.CaptureMotion();
		writer.StartArray();
		for (float value : {motion.position.x, motion.position.y, motion.position.z, motion.yaw, motion.turnVelocity, motion.linearSpeed, motion.actualSpeed,
			snapshot.destination.x, snapshot.destination.y, snapshot.destination.z, static_cast<float>(snapshot.state), static_cast<float>(snapshot.action), static_cast<float>(snapshot.patrolIndex),
			snapshot.stateTime, snapshot.actionTime, snapshot.hiddenTime, snapshot.unreachableTime, snapshot.resumeAfterRoar ? 1.0f : 0.0f}) { writer.Double(value); }
		writer.Double(snapshot.deferredSound ? 1 : 0);
		if (snapshot.deferredSound)
		{
			const SoundStimulus& sound = *snapshot.deferredSound;
			for (double value : {static_cast<double>(sound.position.x), static_cast<double>(sound.position.y), static_cast<double>(sound.position.z), static_cast<double>(sound.radius), static_cast<double>(sound.kind), static_cast<double>(sound.floor), sound.player ? 1.0 : 0.0, static_cast<double>(sound.sequence), sound.crossFloor ? 1.0 : 0.0, sound.ignoreRadius ? 1.0 : 0.0, static_cast<double>(sound.priority), sound.reaction ? static_cast<double>(*sound.reaction) : -1.0}) { writer.Double(value); }
		}
		writer.EndArray();
	}
	writer.EndArray();
	writer.Key("doors"); writer.StartArray();
	const auto saveDoor = [&](DoorComponent* door)
	{
		const auto time = v4->doorTimers.find(door);
		const auto knocks = v4->doorKnocks.find(door);
		writer.StartArray(); writer.Double(time == v4->doorTimers.end() ? 0 : time->second); writer.Int(knocks == v4->doorKnocks.end() ? 0 : knocks->second); writer.EndArray();
	};
	saveDoor(exitDoor);
	for (const ContentGameplayBinding& binding : contentScene->gameplay) { if (binding.door) { saveDoor(binding.door); } }
	writer.EndArray(); writer.EndObject();
	return {buffer.GetString(), buffer.GetSize()};
}

void BabyDollApplication::RestoreV4Checkpoint()
{
	if (!v4 || checkpoint.v4State.empty()) { return; }
	rapidjson::Document document;
	document.Parse(checkpoint.v4State.c_str());
	if (document.HasParseError() || !document.IsObject() || !document.HasMember("monsters") || !document["monsters"].IsArray() || document["monsters"].Size() != 2) { return; }
	v4->shutterClosed = document.HasMember("shutter") && document["shutter"].IsBool() && document["shutter"].GetBool();
	if (document.HasMember("deaths") && document["deaths"].IsInt()) { deaths = (std::max)(deaths, document["deaths"].GetInt()); }
	if (document.HasMember("ignored") && document["ignored"].IsInt()) { v4->ignoredMistakes = (std::max)(v4->ignoredMistakes, document["ignored"].GetInt()); }
	space.obstacles[v4->shutterObstacle].enabled = v4->shutterClosed;
	for (int floor = 0; floor < 2; ++floor)
	{
		const auto& row = document["monsters"][floor];
		if (row.IsNull())
		{
			if (v4->monsters[floor]) { world->DestroyGameObject(v4->monsters[floor]->GetGameObject()); v4->monsters[floor] = nullptr; }
			continue;
		}
		if (!row.IsArray() || (row.Size() != 18 && row.Size() != 19 && row.Size() != 31)) { continue; }
		bool valid = true;
		for (rapidjson::SizeType index = 0; index < row.Size(); ++index)
		{
			const auto& value = row[index];
			if (!value.IsNumber() || !std::isfinite(value.GetDouble()) || std::abs(value.GetDouble()) > (index == 26 ? 9007199254740991.0 : 100000.0)) { valid = false; }
		}
		if (!valid || row[10].GetFloat() < 0 || row[10].GetFloat() > 2 || row[11].GetFloat() < 0 || row[11].GetFloat() > 6) { continue; }
		if (!v4->monsters[floor])
		{
			GameObject* object = world->CreateGameObject(floor ? "1F Stitches AI" : "B1F Stitches AI", {});
			v4->monsters[floor] = static_cast<StitchBrainComponent*>(object->AddComponent(std::make_unique<StitchBrainComponent>()));
			std::vector<Vector3> route;
			for (const ContentItem& item : contentScene->document.items) { if (item.enabled && item.kind == ContentKind::Patrol && config.FloorAt(item.transform.position.y) == floor) { route.push_back(item.transform.position); } }
			v4->monsters[floor]->SetPatrolRoute(std::move(route));
		}
		StitchSnapshot snapshot;
		snapshot.movement.RestoreMotion({{row[0].GetFloat(), row[1].GetFloat(), row[2].GetFloat()}, row[3].GetFloat(), row[4].GetFloat(), row[5].GetFloat(), row[6].GetFloat()});
		snapshot.destination = {row[7].GetFloat(), row[8].GetFloat(), row[9].GetFloat()};
		snapshot.state = static_cast<StitchState>(static_cast<int>(row[10].GetFloat()));
		snapshot.action = static_cast<StitchAction>(static_cast<int>(row[11].GetFloat()));
		snapshot.patrolIndex = static_cast<int>(row[12].GetFloat());
		snapshot.stateTime = row[13].GetFloat(); snapshot.actionTime = row[14].GetFloat(); snapshot.hiddenTime = row[15].GetFloat(); snapshot.unreachableTime = row[16].GetFloat(); snapshot.resumeAfterRoar = row[17].GetFloat() != 0;
		if (row.Size() == 31 && row[18].GetFloat() == 1)
		{
			SoundStimulus sound; sound.position = {row[19].GetFloat(), row[20].GetFloat(), row[21].GetFloat()}; sound.radius = row[22].GetFloat();
			sound.kind = static_cast<SoundKind>(static_cast<int>(row[23].GetFloat())); sound.floor = static_cast<int>(row[24].GetFloat()); sound.player = row[25].GetFloat() != 0; sound.sequence = static_cast<std::uint64_t>(row[26].GetDouble());
			sound.crossFloor = row[27].GetFloat() != 0; sound.ignoreRadius = row[28].GetFloat() != 0; sound.priority = static_cast<int>(row[29].GetFloat());
			if (row[30].GetFloat() >= 0) { sound.reaction = static_cast<StitchState>(static_cast<int>(row[30].GetFloat())); }
			snapshot.deferredSound = sound;
		}
		v4->monsters[floor]->Restore(snapshot);
	}
	v4->activeFloor = config.FloorAt(player->GetPosition().y);
	brain = v4->monsters[v4->activeFloor];
	v4->doorTimers.clear(); v4->doorKnocks.clear();
	if (document.HasMember("doors") && document["doors"].IsArray())
	{
		rapidjson::SizeType index = 0;
		const auto restoreDoor = [&](DoorComponent* door)
		{
			if (index >= document["doors"].Size()) { return; }
			const auto& row = document["doors"][index++];
			if (row.IsArray() && row.Size() == 2 && row[0].IsNumber() && row[1].IsInt()) { v4->doorTimers[door] = row[0].GetFloat(); v4->doorKnocks[door] = row[1].GetInt(); }
		};
		restoreDoor(exitDoor);
		for (const ContentGameplayBinding& binding : contentScene->gameplay) { if (binding.door) { restoreDoor(binding.door); } }
	}
}
