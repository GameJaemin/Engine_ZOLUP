#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "AssetManager.h"
#include "Audio/AudioClip.h"
#include "Audio/AudioSystem.h"
#include "BabyDollApplication.h"
#include "CheckpointWriter.h"
#include "InteractionVolumes.h"
#include "Component/AnimationComponent.h"
#include "Component/BoxColliderComponent.h"
#include "InteractionTrigger.h"
#include "SceneryCollision.h"
#include "HideTableStages.h"
#include "Physics/CollisionProfile.h"
#include "Component/CameraComponent.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "GameRig.h"
#include "Core/Log.h"
#include "PatrolRouteAuthoring.h"
#include "Engine.h"
#include "GameObject.h"
#include "OrbitCameraComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "ObjectSoundRings.h"
#include "VoxelDollComponent.h"
#include "LevelScenario.h"
#include "LureMotion.h"
#include "LevelTransitionComponent.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "Prefab/Prefab.h"
#include "PrototypeMapComponent.h"
#include "ProximityLightComponent.h"
#include "World.h"
#include <filesystem>
#include <unordered_set>
#include <algorithm>
#include <map>

namespace
{
	// Content items carry world poses (read with GetWorldTransform). A placed
	// object under a parent (the points of a Patrol Route) stores a local pose,
	// so writing the world pose there applied the parent twice: the B1 patrol
	// points (route at y -3000, turned 90 degrees) ended at y -6000 and turned
	// 180, Stitch had no route to any of them and stood still after a chase.
	void SetWorldPose(GameObject& object, const Transform& world)
	{
		auto* transform = object.GetComponent<TransformComponent>();
		const GameObject* parent = object.GetParent();
		Matrix4x4 inverse;
		if (!parent || !parent->GetComponent<TransformComponent>()->GetWorldMatrix().GetAffineInverse(inverse))
		{
			transform->SetTransform(world);
			return;
		}
		Transform local = Transform::CreateFromMatrix(world.ToMatrix() * inverse);
		transform->SetTransform(local);
	}

	// Double-door art (B1F_DoorBreak): each leaf hangs on a bone (L_Root / R_Root)
	// at its centre. Swing both on their outer edges (the side away from the
	// other leaf) by yaw * opening, towards side (+1/-1 along the art's local z).
	// side 0 picks the side away from the player. Returns the side used.
	float PoseDoorLeaves(GameObject& node, float opening, float yaw, float side, const Vector3& player)
	{
		if (auto* animation = node.GetComponent<AnimationComponent>(); animation && animation->GetModel())
		{
			const auto& nodes = animation->GetModel()->sceneNodes;
			std::size_t leaf[2] = {nodes.size(), nodes.size()};
			for (std::size_t i = 0; i < nodes.size(); ++i)
			{
				if (nodes[i].name == "L_Root") leaf[0] = i;
				if (nodes[i].name == "R_Root") leaf[1] = i;
			}
			const auto& rest = animation->GetRestPose();
			if (leaf[0] < rest.size() && leaf[1] < rest.size())
			{
				if (side == 0.0f)
				{
					Matrix4x4 inverse;
					const Matrix4x4 world = node.GetComponent<TransformComponent>()->GetWorldMatrix();
					const float z = world.GetAffineInverse(inverse) ? inverse.TransformPoint(player).z : 0.0f;
					side = z > rest[leaf[0]].position.z ? -1.0f : 1.0f;
				}
				std::vector<Transform> pose = animation->GetPose();
				for (int k = 0; k < 2; ++k)
				{
					const Vector3 self = rest[leaf[k]].position, other = rest[leaf[1 - k]].position;
					const Vector3 hinge = self + (self - other) * 0.5f; // leaves meet in the middle
					const Vector3 arm = self - hinge;
					// Pick the turn that brings the leaf's free edge to the wanted side.
					const auto turn = [](float a) { return Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({0, a, 0})); };
					const float sweep = turn(std::abs(yaw)).TransformPoint(arm).z * side > 0.0f ? std::abs(yaw) : -std::abs(yaw);
					const float angle = sweep * opening;
					const Matrix4x4 r = turn(angle);
					pose[leaf[k]].position = hinge + r.TransformPoint(arm);
					pose[leaf[k]].rotation = Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(rest[leaf[k]].rotation) * r);
				}
				animation->SetPose(std::move(pose));
			}
		}
		for (auto* child : node.GetChildren())
			if (!child->IsPendingDestroy()) side = PoseDoorLeaves(*child, opening, yaw, side, player);
		return side;
	}

	// Interaction triggers (Pawn-only sensors on placements) start switched off
	// in Play and hold a body only near the player (InteractionOverlaps), so they
	// cost nothing at load; every other box collider is a permanent body.
	bool CountsTowardPhysicsBudget(const GameObject& object)
	{
		// Scenery colliders (walls, floors, props on map art) are game collision in
		// GameplaySpace; their static bodies are cheap and are not counted.
		return object.GetComponent<BoxColliderComponent>() && !InteractionTrigger::IsTriggerObject(object) && !SceneryCollision::IsScenery(object);
	}

	const ContentItem* SourceItem(const ContentDocument& document, const std::string& source)
	{
		for (const ContentItem& item : document.items)
		{
			if (item.source == source)
			{
				return &item;
			}
		}
		return nullptr;
	}
} // namespace
Transform ContentWorldTransform(const ContentSceneState& editor, const ContentItem& item)
{
	Transform result = item.transform;
	if (editor.absolutePlacements) { return result; }
	const auto binding = editor.bases.find(item.source);
	if (!item.source.empty() && binding != editor.bases.end() && !binding->second.driverSource.empty())
	{
		const ContentItem* driver = SourceItem(editor.document, binding->second.driverSource);
		const ContentItem* initial = SourceItem(editor.original, binding->second.driverSource);
		if (driver && initial)
		{
			result.position += driver->transform.position - initial->transform.position;
		}
	}
	return result;
}
bool ContentPlacementEnabled(const ContentSceneState& editor, const ContentItem& item)
{
	if (!item.enabled)
	{
		return false;
	}
	const auto binding = editor.bases.find(item.source);
	if (!item.source.empty() && binding != editor.bases.end() && !binding->second.driverSource.empty())
	{
		if (const ContentItem* driver = SourceItem(editor.document, binding->second.driverSource))
		{
			return driver->enabled;
		}
	}
	return true;
}
namespace
{
	template <class T>
	T* Add(GameObject& o)
	{
		auto p = std::make_unique<T>();
		auto* result = p.get();
		o.AddComponent(std::move(p));
		return result;
	}
	std::vector<GameObject*> Tree(GameObject& root)
	{
		std::vector<GameObject*> result{&root};
		for (std::size_t n = 0; n < result.size(); ++n)
		{
			const auto& c = result[n]->GetChildren();
			result.insert(result.end(), c.begin(), c.end());
		}
		return result;
	}
	void Bounds(const Vector3& low, const Vector3& high, const Matrix4x4& m, Vector3& a, Vector3& b)
	{
		a = {1e9f, 1e9f, 1e9f};
		b = {-1e9f, -1e9f, -1e9f};
		for (int n = 0; n < 8; ++n)
		{
			const auto p = m.TransformPoint({n & 1 ? high.x : low.x, n & 2 ? high.y : low.y, n & 4 ? high.z : low.z});
			a = {(std::min)(a.x, p.x), (std::min)(a.y, p.y), (std::min)(a.z, p.z)};
			b = {(std::max)(b.x, p.x), (std::max)(b.y, p.y), (std::max)(b.z, p.z)};
		}
	}
	GameObject* CopyVisual(World& target, GameObject& source, GameObject* parent = nullptr)
	{
		auto* o = target.CreateGameObject(source.GetName(), source.GetComponent<TransformComponent>()->GetTransform());
		if (!o)
		{
			return nullptr;
		}
		if (parent)
		{
			o->SetParent(parent);
		}
		if (auto* c = source.GetComponent<StaticMeshComponent>())
		{
			auto* d = Add<StaticMeshComponent>(*o);
			d->SetStaticMesh(c->GetStaticMesh());
			d->SetMaterials(c->GetMaterials());
		}
		const auto copyLight = [&](LightComponent* src, LightComponent* dst)
		{dst->SetColor(src->GetColor());dst->SetIntensity(src->GetIntensity());dst->SetEnabled(src->IsEnabled()); };
		if (auto* c = source.GetComponent<PointLightComponent>())
		{
			auto* d = Add<PointLightComponent>(*o);
			copyLight(c, d);
			d->SetRange(c->GetRange());
		}
		if (auto* c = source.GetComponent<SpotLightComponent>())
		{
			auto* d = Add<SpotLightComponent>(*o);
			copyLight(c, d);
			d->SetRange(c->GetRange());
			d->SetOuterConeAngleDegrees(c->GetOuterConeAngleDegrees());
		}
		if (auto* c = source.GetComponent<SkyLightComponent>())
		{
			auto* d = Add<SkyLightComponent>(*o);
			d->SetSourceType(c->GetSourceType());
			d->SetCubemap(c->GetCubemap());
			d->SetColor(c->GetColor());
			d->SetIntensity(c->GetIntensity());
			d->SetEnabled(c->IsEnabled());
		}
		if (auto* c = source.GetComponent<DirectionalLightComponent>())
		{
			copyLight(c, Add<DirectionalLightComponent>(*o));
		}
		if (auto* c = source.GetComponent<SkyboxComponent>())
		{
			auto* d = Add<SkyboxComponent>(*o);
			d->SetFaces(c->GetFaces());
			d->SetEnabled(c->IsEnabled());
		}
		for (auto* child : source.GetChildren())
		{
			CopyVisual(target, *child, o);
		}
		return o;
	}
	void CopyPhysical(GameObject& source, GameObject& destination)
	{
		const std::vector<GameObject*> originals = Tree(source), copies = Tree(destination);
		for (std::size_t n = 0; n < originals.size(); ++n)
		{
			if (const BoxColliderComponent* box = originals[n]->GetComponent<BoxColliderComponent>())
			{
				BoxColliderComponent* clone = Add<BoxColliderComponent>(*copies[n]);
				(void)clone->SetLocalBox(box->GetLocalCenter(), box->GetLocalHalfExtents());
				// Keep the collision settings too: an interaction trigger must stay a
				// Pawn-only sensor, never become a default blocking box.
				(void)clone->SetCollisionChannel(box->GetCollisionChannel());
				for (std::size_t c = 0; c < MaxCollisionChannelCount; ++c)
				{
					const auto channel = static_cast<CollisionChannel>(c);
					if (CollisionProfile::Get().IsChannelDefined(channel))
						(void)clone->SetResponseToChannel(channel, box->GetResponseToChannel(channel));
				}
			}
			if (const RigidBodyComponent* body = originals[n]->GetComponent<RigidBodyComponent>())
			{
				Add<RigidBodyComponent>(*copies[n])->SetSimulatePhysics(body->IsSimulatingPhysics());
			}
		}
	}
	void BindCopiedLamp(GameObject& root, std::vector<ProximityLightComponent*>& lamps, std::vector<bool>& deleted)
	{
		GameObject* diffuser = nullptr;
		for (GameObject* node : Tree(root))
		{
			if (node->GetName() == "Emissive lamp diffuser")
			{
				diffuser = node;
			}
		}
		for (GameObject* node : Tree(root))
		{
			if (node->GetComponent<PointLightComponent>())
			{
				ProximityLightComponent* proximity = Add<ProximityLightComponent>(*node);
				lamps.push_back(proximity);
				deleted.push_back(false);
				if (diffuser)
				{
					std::array<std::shared_ptr<const Material>, 3> materials;
					const char* names[]{"LampOff", "LampWarmDim", "LampWarmOn"};
					for (int n = 0; n < 3; ++n)
					{
						materials[n] = AssetManager::Get().LoadMaterial(std::string("Game/Content/BabyDoll/Materials/") + names[n] + ".material.json");
					}
					proximity->BindEmissiveVisual(*diffuser, materials);
				}
			}
		}
	}
	std::optional<Prefab> VisualPrefab(const std::string& asset)
	{
		const auto prefab = AssetManager::Get().LoadPrefab(asset);
		if (!prefab)
		{
			return std::nullopt;
		}
		Prefab result = *prefab;
		for (auto& object : result.objects)
		{
			std::erase_if(object.components, [](const ComponentSnapshot& c)
						  { return c.typeName == "BoxColliderComponent" || c.typeName == "RigidBodyComponent"; });
		}
		return result;
	}
	// A Ground region as a walkable patch. Unturned regions rise along +z; a region
	// turned in 90-degree steps of yaw rises along its turned +z (world x or z).
	GroundPatch GroundPatchOf(const ContentItem& i)
	{
		const Transform turn{{}, i.transform.rotation, {1, 1, 1}};
		const Matrix4x4 m = turn.ToMatrix();
		const Vector3 forward = m.TransformPoint({0, 0, 1}) - m.TransformPoint({});
		const bool alongX = std::abs(forward.x) > 0.5f;
		const float halfX = (alongX ? i.halfExtents.z * i.transform.scale.z : i.halfExtents.x * i.transform.scale.x);
		const float halfZ = (alongX ? i.halfExtents.x * i.transform.scale.x : i.halfExtents.z * i.transform.scale.z);
		const Vector3 ext{halfX, 1, halfZ};
		GroundPatch p;
		p.minimum = i.transform.position - ext;
		p.maximum = i.transform.position + ext;
		const float base = i.transform.position.y, top = base + i.groundRise * i.transform.scale.y;
		// The region's own start (local -z edge) sits at the low edge unless it faces -x/-z.
		const bool reversed = (alongX ? forward.x : forward.z) < 0;
		p.startHeight = reversed ? top : base;
		p.endHeight = reversed ? base : top;
		p.steps = i.order;
		p.treadThickness = GroundPatch::StairTreadThickness * i.transform.scale.y;
		p.alongX = alongX;
		return p;
	}

	void ContentVisual(World& target, GameObject& root, const ContentItem& item)
	{
		const std::string path = !item.visualAsset.empty() ? item.visualAsset : (item.kind == ContentKind::Model ? item.asset : "");
		if (path.empty())
		{
			return;
		}
		const auto prefab = VisualPrefab(path);
		if (!prefab)
		{
			return;
		}
		for (GameObject* node : Tree(root))
		{
			if (auto* mesh = node->GetComponent<StaticMeshComponent>())
			{
				mesh->SetStaticMesh(nullptr);
			}
		}
		if (GameObject* visual = InstantiatePrefab(target, *prefab, {}))
		{
			visual->SetParent(&root);
			visual->GetComponent<TransformComponent>()->SetTransform(item.visualTransform);
			visual->SetName("Content visual");
		}
	}
	void LightSettings(GameObject& root, const ContentItem& i)
	{
		if (i.kind != ContentKind::PointLight && i.kind != ContentKind::SpotLight)
		{
			return;
		}
		for (auto* o : Tree(root))
		{
			if (auto* l = o->GetComponent<LightComponent>())
			{
				l->SetColor(i.color);
				l->SetIntensity(i.intensity);
				l->SetEnabled(i.enabled);
			}
			if (auto* l = o->GetComponent<PointLightComponent>())
			{
				l->SetRange(i.range);
			}
			if (auto* l = o->GetComponent<SpotLightComponent>())
			{
				l->SetRange(i.range);
				l->SetOuterConeAngleDegrees(i.cone);
			}
			if (auto* l = o->GetComponent<ProximityLightComponent>())
			{
				l->SetProximityEnabled(i.proximity);
				l->SetDarkRadius(i.darkRadius);
				l->SetFlickerTime(i.flickerTime);
				l->SetBaseIntensity(i.intensity);
			}
		}
	}
	ContentItem Marker(const std::string& id, ContentKind kind, const Vector3& p)
	{
		ContentItem i;
		i.id = id;
		i.name = id;
		i.kind = kind;
		i.transform.position = p;
		return i;
	}
	void ComposeSpace(const ContentSceneState& e, GameplaySpace& result)
	{
		result = e.originalSpace;
		std::vector<std::pair<Vector3, Vector3>> monsterBlocked;
		for (ContentItem i : e.document.items)
		{
			i.transform = ContentWorldTransform(e, i);
			i.enabled = ContentPlacementEnabled(e, i);
			if (i.source == "Ground floor#0")
			{
				result.baseGroundEnabled = i.enabled;
				result.baseGroundTransform = i.transform;
			}
			if (auto b = e.bases.find(i.source); b != e.bases.end())
			{
				for (const auto& ob : b->second.obstacles)
				{
					Vector3 low, high;
					Bounds(i.kind == ContentKind::Obstacle ? i.halfExtents * -1.0f : ob.minimum, i.kind == ContentKind::Obstacle ? i.halfExtents : ob.maximum, i.transform.ToMatrix(), low, high);
					result.obstacles[ob.index] = {low, high, i.enabled && i.collision, ob.groundOnly, ob.passHeight};
				}
			}
			if (i.enabled && !i.templateSource.empty())
			{
				if (i.templateSource == "Ground floor#0")
				{
					result.additionalGroundFloors.push_back(i.transform);
				}
				if (i.collision)
				{
					if (auto binding = e.bases.find(i.templateSource); binding != e.bases.end())
					{
						for (const ContentObstacleBinding& ob : binding->second.obstacles)
						{
							Vector3 low, high;
							Bounds(i.kind == ContentKind::Obstacle ? i.halfExtents * -1.0f : ob.minimum, i.kind == ContentKind::Obstacle ? i.halfExtents : ob.maximum, i.transform.ToMatrix(), low, high);
							result.obstacles.push_back({low, high, true, ob.groundOnly, ob.passHeight});
						}
					}
				}
			}
			if (i.kind == ContentKind::Ground)
			{
				for (std::size_t n = 0; n < result.groundPatches.size(); ++n)
				{
					if (i.source == "ground:" + std::to_string(n))
					{
						auto& p = result.groundPatches[n];
						p = GroundPatchOf(i);
						if (!i.enabled)
						{
							p.minimum = {100000, 0, 100000};
							p.maximum = {100001, 0, 100001};
						}
					}
				}
			}
			if (i.enabled && i.kind == ContentKind::Ground && i.source.empty())
			{
				const GroundPatch& patch = result.groundPatches.emplace_back(GroundPatchOf(i));
				result.halfWidth = (std::max)({result.halfWidth, std::abs(patch.minimum.x), std::abs(patch.maximum.x)});
				result.halfDepth = (std::max)({result.halfDepth, std::abs(patch.minimum.z), std::abs(patch.maximum.z)});
			}
			if (i.enabled && i.source.empty() && i.templateSource.empty() && i.collision && (i.kind == ContentKind::Box || i.kind == ContentKind::Model || i.kind == ContentKind::Obstacle))
			{
				Vector3 low, high;
				Bounds(i.collisionOffset - i.halfExtents, i.collisionOffset + i.halfExtents, i.transform.ToMatrix(), low, high);
				result.obstacles.push_back({low, high, true, false, i.behavior == ContentBehavior::Hiding ? 45.0f : 0.0f});
				// 비스듬히 돌린 배치는 감싸는 월드 상자 대신 같은 각도로 돌린 박스로 막는다.
				result.obstacles.back().SetTurnedBox(i.transform.ToMatrix(), i.collisionOffset, i.halfExtents);
			}
			if (i.enabled && i.monsterBlocked)
			{
				Vector3 low, high;
				Bounds(i.halfExtents * -1.0f, i.halfExtents, i.transform.ToMatrix(), low, high);
				monsterBlocked.push_back({low, high});
			}
		}
		// Stitch-only walls go after every placement obstacle: other code recounts
		// placement obstacle indices in document order. The player (120cm, crawl
		// 75cm) fits under the pass height, the 296cm creature does not, so it never
		// paths or steps inside. They neither stop sound nor pull the camera in.
		constexpr float PlayerOnlyPassHeight = 200.0f;
		for (const auto& [low, high] : monsterBlocked)
			result.obstacles.push_back({low, high, true, false, PlayerOnlyPassHeight, false});
		// Map art colliders come last, so no placement obstacle index moves.
		SceneryCollision::Append(e.scenery, result);
	}
} // namespace

void ComposeContentGameplaySpace(const ContentSceneState& scene, GameplaySpace& result)
{
	ComposeSpace(scene, result);
}

void BabyDollApplication::InitializeContentScene()
{
	auto& e = *contentScene;
	e.originalSpace = space;
	e.originalTraversal = traversal->links;
	e.scenery = SceneryCollision::Collect(*world);
	Log::Write(LogLevel::Info, "SceneryCollision", "Map art colliders: " + std::to_string(e.scenery.obstacles.size()) + " obstacles, " + std::to_string(e.scenery.ground.size()) + " floors");
	e.original = {};
}

// The Player Start's visualAsset (a .gltf or prefab) replaces the voxel teddy's
// meshes. The voxel doll keeps driving the visual root (yaw, bob, lean, crouch)
// and its hand anchors, so a static model works as the player without clips.
void BabyDollApplication::ApplyPlayerStartCharacter(const ContentItem& start)
{
	if (start.visualAsset.empty() || !playerVisual || !doll) { return; }
	if (GameRig::FindPart(playerObject, "Player Start character")) { return; }
	const auto prefab = VisualPrefab(start.visualAsset);
	if (!prefab)
	{
		Log::Write(LogLevel::Warning, "BabyDoll", "Player Start character could not be loaded: " + start.visualAsset);
		return;
	}
	std::vector<GameObject*> keep;
	for (GameObject* key : {carriedKeyVisual, secondCarriedKey})
		if (key) { const auto tree = Tree(*key); keep.insert(keep.end(), tree.begin(), tree.end()); }
	for (const TransformComponent* part : {doll->GetBody(), doll->GetHead(), doll->GetLeftArm(), doll->GetRightArm(), doll->GetLeftLeg(), doll->GetRightLeg()})
	{
		GameObject* object = part ? world->FindGameObject(part->GetGameObject()->GetObjectID()) : nullptr;
		if (!object) { continue; }
		for (GameObject* node : Tree(*object))
			if (std::find(keep.begin(), keep.end(), node) == keep.end())
				if (auto* mesh = node->GetComponent<StaticMeshComponent>()) { mesh->SetStaticMesh(nullptr); }
	}
	GameObject* visual = InstantiatePrefab(*world, *prefab, {});
	if (!visual || !visual->SetParent(playerVisual)) { return; }
	visual->GetComponent<TransformComponent>()->SetTransform(start.visualTransform);
	visual->SetName("Player Start character");
	Log::Write(LogLevel::Info, "BabyDoll", "Player character: " + start.visualAsset);
}

bool BabyDollApplication::ApplyContentScene()
{
	auto& e = *contentScene;
	std::string error;
	if (!ValidateContentPlay(error))
	{
		e.status = error;
		return false;
	}
	std::vector<std::pair<int, Vector3>> ordered;
	std::vector<TraversalLink> placedLinks;
	monsterPlaced = false;
	if (placedPlayerPose)
	{
		playerStart = placedPlayerPose->position;
		playerStartYaw = placedPlayerPose->rotation.ToEulerAngles().yaw;
	}
	exitGoalEnabled = false;
	e.gameplay.clear();
	e.runtimeRoots.clear();
	deletedLamps.assign(lamps.size(), false);
	std::unordered_map<std::string, GameObject*> clones;
	// Build copies before original placements can be hidden or marked for destruction.
	for (const ContentItem& item : e.document.items)
	{
		if (item.enabled && !item.templateSource.empty())
		{
			const ContentBaseBinding& binding = e.bases.at(item.templateSource);
			if (GameObject* source = world->FindGameObject(binding.object))
			{
				GameObject* copy = CopyVisual(*world, *source);
				copy->SetName(item.name);
				copy->GetComponent<TransformComponent>()->SetTransform(item.transform);
				CopyPhysical(*source, *copy);
				clones[item.id] = copy;
				bool lamp = false;
				for (GameObject* node : Tree(*source))
				{
					if (node->GetComponent<ProximityLightComponent>())
					{
						lamp = true;
					}
				}
				if (lamp)
				{
					BindCopiedLamp(*copy, lamps, deletedLamps);
				}
			}
		}
	}
	std::size_t copyObstacleIndex = e.originalSpace.obstacles.size();
	for (ContentItem i : e.document.items)
	{
		i.transform = ContentWorldTransform(e, i);
		i.enabled = ContentPlacementEnabled(e, i);
		const auto b = e.bases.find(i.source);
		if (IsContentDoor(i))
		{
			doorEnabled = i.enabled;
			layout.doorPosition = i.transform.position - Vector3{0, 215, 0};
			layout.doorYaw = i.transform.rotation.ToEulerAngles().yaw;
			exitDoor->position = layout.doorPosition;
			audio.SetDoorCueOverrides(i.doorOpenWav, i.doorCloseWav);
		}
		if (i.kind == ContentKind::Exit)
		{
			if (i.enabled)
			{
				exitGoalEnabled = true;
				exitGoalTransform = i.transform;
				exitGoalTransform.scale = {i.halfExtents.x * i.transform.scale.x,
					i.halfExtents.y * i.transform.scale.y, i.halfExtents.z * i.transform.scale.z};
			}
		}
		else if (IsContentExit(i))
		{
			exitGoalEnabled = i.enabled;
			exitGoalTransform = i.transform;
			exitGoalTransform.position = i.transform.ToMatrix().TransformPoint({0, -50, 0});
			exitGoalTransform.scale = {50 * i.transform.scale.x, 5, 50 * i.transform.scale.z};
		}
		if (i.source == "Ground floor#0")
		{
			space.baseGroundEnabled = i.enabled;
			space.baseGroundTransform = i.transform;
		}
		if (!i.source.empty() && b == e.bases.end() && i.kind != ContentKind::Ground)
		{
			e.status = "Unknown source: " + i.source;
			return false;
		}
		if (b != e.bases.end())
		{
			const auto& binding = b->second;
			GameObject* root = world->FindGameObject(binding.object);
			if (root)
			{
				e.runtimeRoots[i.id] = root->GetObjectID();
				SetWorldPose(*root, i.transform);
				if (root == keyVisual)
				{
					brassKeyEnabled = i.enabled;
					layout.keyPosition = i.transform.position - Vector3{0, 100, 0};
				}
				if (root == secondKeyVisual)
				{
					silverKeyEnabled = i.enabled;
					silverKeyPosition = i.transform.position - Vector3{0, 100, 0};
				}
				LightSettings(*root, i);
				if (i.source.starts_with("Jolt crate#"))
				{
					physicsProps.SetSpawn(root->GetObjectID(), i.transform);
				}
				if (binding.table >= 0)
				{
					tables[binding.table]->center = i.transform.position;
					deletedTables[binding.table] = !i.enabled;
				}
				if (!i.enabled)
				{
					for (auto* node : Tree(*root))
					{
						if (auto* mesh = node->GetComponent<StaticMeshComponent>())
						{
							mesh->SetStaticMesh(nullptr);
						}
						if (auto* sky = node->GetComponent<SkyboxComponent>())
						{
							sky->SetEnabled(false);
						}
						if (auto* light = node->GetComponent<LightComponent>())
						{
							light->SetEnabled(false);
						}
						// A disabled placement keeps its object; its interaction trigger only goes off.
						if (InteractionTrigger::IsTriggerObject(*node))
						{
							InteractionTrigger::SetOn(*node->GetComponent<BoxColliderComponent>(), false);
						}
						else if (auto* box = node->GetComponent<BoxColliderComponent>())
						{
							box->UnregisterStaticBody();
							node->Destroy();
						}
						for (std::size_t k = 0; k < lamps.size(); ++k)
						{
							if (lamps[k]->GetGameObject() == node)
							{
								deletedLamps[k] = true;
							}
						}
					}
				}
			}
			for (const auto& ob : binding.obstacles)
			{
				auto& target = space.obstacles[ob.index];
				Vector3 low, high;
				if (i.kind == ContentKind::Obstacle)
				{
					Bounds(i.halfExtents * -1.0f, i.halfExtents, i.transform.ToMatrix(), low, high);
				}
				else
				{
					Bounds(ob.minimum, ob.maximum, i.transform.ToMatrix(), low, high);
				}
				target = {low, high, i.enabled && i.collision, ob.groundOnly, ob.passHeight};
			}
		}

		GameObject* placed = nullptr;
		if (const auto p = e.placedRoots.find(i.id); p != e.placedRoots.end()) { placed = world->FindGameObject(p->second); }
		if (placed && !i.enabled)
		{
			// A disabled placement stays in the World but shows and lights nothing.
			for (auto* node : Tree(*placed))
			{
				if (auto* mesh = node->GetComponent<StaticMeshComponent>()) { mesh->SetStaticMesh(nullptr); }
				if (auto* light = node->GetComponent<LightComponent>()) { light->SetEnabled(false); }
			}
		}
		if (!i.enabled)
		{
			continue;
		}
		if (i.kind == ContentKind::PlayerStart)
		{
			playerStart = i.transform.position;
			playerStartYaw = i.transform.rotation.ToEulerAngles().yaw;
		}
		if (i.kind == ContentKind::MonsterStart)
		{
			monsterStart = i.transform.position;
			brain->SetStartYaw(i.transform.rotation.ToEulerAngles().yaw);
			monsterPlaced = true;
		}
		if (i.kind == ContentKind::Traversal)
		{
			TraversalLink link;
			for (std::size_t index = 0; index < e.originalTraversal.size(); ++index)
			{
				if ((i.templateSource.empty() ? i.source : i.templateSource) == "traversal:" + std::to_string(index))
				{
					link = e.originalTraversal[index];
				}
			}
			const Vector3 delta = i.transform.position - link.start;
			link.start = i.transform.position;
			link.end = i.transform.position + i.respawnOffset;
			link.cameraPosition += delta;
			link.cameraTarget += delta;
			link.kind = static_cast<TraversalKind>((std::clamp)(i.order, 0, 2));
			link.width = i.range;
			placedLinks.push_back(link);
		}
		if (i.kind == ContentKind::Patrol)
		{
			ordered.push_back({i.order, i.transform.position});
		}
		if (i.source.empty())
		{
			GameObject* added = nullptr;
			if (!i.templateSource.empty())
			{
				const ContentBaseBinding& binding = e.bases.at(i.templateSource);
				const auto clone = clones.find(i.id);
				if (clone != clones.end())
				{
					added = clone->second;
				}
				if (binding.table >= 0 && added)
				{
					HideTableComponent* table = Add<HideTableComponent>(*added);
					table->center = i.transform.position;
					table->obstacleIndex = copyObstacleIndex;
					tables.push_back(table);
					deletedTables.push_back(false);
					GameObject* top = nullptr;
					for (GameObject* node : Tree(*added))
					{
						if (node->GetName() == "Table top")
						{
							top = node;
						}
					}
					if (!top)
					{
						return false;
					}
					tableVisuals.push_back(top);
				}
				if (added && added->GetComponent<RigidBodyComponent>())
				{
					physicsProps.AddAuthored(added->GetObjectID(), i.transform, copyObstacleIndex);
				}
				if (added)
				{
					LightSettings(*added, i);
				}
				if (i.collision)
				{
					copyObstacleIndex += binding.obstacles.size();
				}
				if (added)
				{
					e.runtimeRoots[i.id] = added->GetObjectID();
				}
				// A standalone copied collision marker has no visual assembly.
				if (!added && i.kind == ContentKind::Obstacle)
				{
					added = world->CreateGameObject(i.name, i.transform);
				}
				continue;
			}
			bool authoredLight = false;
			if (placed)
			{
				// Use the placed object as the runtime root: its saved children are the art.
				added = placed;
				// A light saved in the map is the source of truth for its own values.
				authoredLight = placed->GetComponent<LightComponent>() != nullptr;
				if ((i.kind == ContentKind::PointLight || i.kind == ContentKind::SpotLight) && !placed->GetComponent<LightComponent>())
				{
					if (i.kind == ContentKind::PointLight) { Add<PointLightComponent>(*added); }
					else { Add<SpotLightComponent>(*added); }
				}
				if (i.proximity && (i.kind == ContentKind::PointLight || i.kind == ContentKind::SpotLight))
				{
					// The light may sit on a child (art lamp); the dimmer goes on that light's object.
					ProximityLightComponent* p = nullptr;
					GameObject* lightNode = nullptr;
					for (GameObject* node : Tree(*added))
					{
						if (!p) { p = node->GetComponent<ProximityLightComponent>(); }
						if (!lightNode && node->GetComponent<LightComponent>()) { lightNode = node; }
					}
					if (!p) { p = Add<ProximityLightComponent>(lightNode ? *lightNode : *added); }
					lamps.push_back(p);
					deletedLamps.push_back(false);
				}
			}
			else
			{
			if (i.kind == ContentKind::Ground)
			{
				added = world->CreateGameObject(i.name, {});
				if (added) { Box("Ground slab", {0, -10, 0}, {i.halfExtents.x * 2, 20, i.halfExtents.z * 2}, i.color, added, false); }
			}
			if (i.kind == ContentKind::Box)
			{
				const Vector3 color = i.color;
				added = Box(i.name, i.transform.position, i.transform.scale * 100.0f, color, nullptr, false);
			}
			if (i.kind == ContentKind::Model && !i.asset.empty())
			{
				if (auto prefab = VisualPrefab(i.asset))
				{
					added = world->CreateGameObject(i.name, {});
				}
				else
				{
					e.status = "Missing model/prefab: " + i.asset;
					return false;
				}
			}
			if (i.kind == ContentKind::Obstacle)
			{
				added = world->CreateGameObject(i.name, {});
			}
			if (i.kind == ContentKind::PointLight || i.kind == ContentKind::SpotLight)
			{
				added = world->CreateGameObject(i.name, {});
				if (i.kind == ContentKind::PointLight)
				{
					Add<PointLightComponent>(*added);
				}
				else
				{
					Add<SpotLightComponent>(*added);
				}
				if (i.proximity)
				{
					auto* p = Add<ProximityLightComponent>(*added);
					lamps.push_back(p);
					deletedLamps.push_back(false);
				}
			}
			} // generated fallback for placements without a map object
			// The Player prefab is its own Player Start. The player shows and lights itself: the
			// scenario's marker hiding (it blanks a marker's meshes) must not reach the character.
			if (added && added == playerObject)
			{
				added->GetComponent<TransformComponent>()->SetTransform(i.transform);
			}
			else if (added)
			{
				e.runtimeRoots[i.id] = added->GetObjectID();
				SetWorldPose(*added, i.transform);
				if (!authoredLight) { LightSettings(*added, i); }
			}
			if (i.collision && (i.kind == ContentKind::Box || i.kind == ContentKind::Model || i.kind == ContentKind::Obstacle))
			{
				Vector3 low, high;
				Bounds(i.halfExtents * -1.0f, i.halfExtents, i.transform.ToMatrix(), low, high);
				space.obstacles.push_back({low, high, true});
				++copyObstacleIndex;
				// Static scenario geometry uses GameplaySpace; no duplicate Jolt bodies are needed.
			}
		}
	}
	// The player's character comes from a Player Start's visualAsset, even when that
	// start is disabled (maps that start at the placed Player keep it off). An
	// enabled start wins over a disabled one.
	{
		const ContentItem* characterStart = nullptr;
		for (const ContentItem& item : e.document.items)
			if (item.kind == ContentKind::PlayerStart && !item.visualAsset.empty()
				&& (!characterStart || (ContentPlacementEnabled(e, item) && !ContentPlacementEnabled(e, *characterStart))))
				characterStart = &item;
		if (characterStart) { ApplyPlayerStartCharacter(*characterStart); }
	}
	CollectProximityLights();
	ComposeContentGameplaySpace(e, space);
	// Put the starts exactly on the floor (Play validation allows them within 25 cm).
	if (const auto ground = space.GroundHeight(playerStart, playerStart.y)) { playerStart.y = *ground; }
	if (const auto ground = space.GroundHeight(monsterStart, monsterStart.y)) { monsterStart.y = *ground; }
	std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b)
					 { return a.first < b.first; });
	std::vector<Vector3> route;
	for (const auto& p : ordered)
	{
		route.push_back(p.second);
	}
	if (auto placedRoute = PatrolRouteAuthoring::Find(*world, {})) { brain->SetPatrolRoute(placedRoute->points, placedRoute->wait); }
	else { brain->SetPatrolRoute(std::move(route)); }
	traversal->links = std::move(placedLinks);
	aiEnabled = monsterPlaced;
	BuildContentGameplay();
	return true;
}

void BabyDollApplication::CollectProximityLights()
{
	// Room Areas of this map, for lights set to "Room".
	lampRooms.clear();
	if (contentScene)
	{
		for (const ContentItem& item : contentScene->document.items)
		{
			if (item.role != "room" || !ContentPlacementEnabled(*contentScene, item)) { continue; }
			ProximityLightRoom room;
			if (!item.transform.ToMatrix().GetAffineInverse(room.toLocal)) { continue; }
			room.halfExtents = item.halfExtents;
			room.floorY = item.transform.position.y;
			room.area = item.halfExtents.x * std::abs(item.transform.scale.x) * item.halfExtents.z * std::abs(item.transform.scale.z);
			lampRooms.push_back(room);
		}
	}
	// Lights the map placed without a content placement (art lights, Kit/Lamp):
	// the component alone is enough. Placement-owned lights were added above.
	std::unordered_set<const ProximityLightComponent*> known(lamps.begin(), lamps.end());
	for (const auto& owned : world->GetGameObjects())
	{
		GameObject* object = owned.get();
		if (!object || object->IsPendingDestroy()) { continue; }
		auto* lamp = object->GetComponent<ProximityLightComponent>();
		if (!lamp || known.contains(lamp)) { continue; }
		bool placementOwned = false;
		for (const GameObject* node = object; node && !placementOwned; node = node->GetParent())
		{
			placementOwned = node->GetComponent<PrototypePlacementComponent>() != nullptr;
		}
		if (placementOwned) { continue; }
		lamps.push_back(lamp);
		deletedLamps.push_back(false);
		known.insert(lamp);
	}
	for (std::size_t index = 0; index < lamps.size(); ++index)
	{
		ProximityLightComponent* lamp = lamps[index];
		if (!lamp || !lamp->GetGameObject() || (index < deletedLamps.size() && deletedLamps[index])) { continue; }
		if (!lamp->HasVisual()) { lamp->BindArtVisual(); }
		lamp->BindSpark();
		const Vector3 position = lamp->GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
		lamp->SetRoom(FindProximityLightRoom(lampRooms, position));
	}
	std::size_t roomed = 0, roomMode = 0;
	for (const ProximityLightComponent* lamp : lamps)
	{
		if (lamp && lamp->GetRoom() >= 0) { ++roomed; }
		if (lamp && lamp->GetModeEnum() == ProximityLightMode::Room) { ++roomMode; }
	}
	Log::Write(LogLevel::Info, "Lamps", std::to_string(lamps.size()) + " Stitch-dimmed lights (" + std::to_string(roomMode) + " by room), "
		+ std::to_string(lampRooms.size()) + " Room Areas, " + std::to_string(roomed) + " lights inside a room");
}

bool BabyDollApplication::ValidateContentPlay(std::string& error, bool requirePlayer) const
{
	const auto& e = *contentScene;
	if (!ValidateContentDocument(e.document, error))
	{
		return false;
	}
	bool hasPlayer = false;
	for (const ContentItem& item : e.document.items)
	{
		if (item.enabled && item.kind == ContentKind::PlayerStart)
		{
			hasPlayer = true;
		}
	}
	if (placedPlayerCount > 1)
	{
		error = "플레이어 캐릭터(Player 프리팹)는 맵에 하나만 배치하세요.";
		return false;
	}
	if (requirePlayer && !hasPlayer && !placedPlayerPose)
	{
		error = "Place a Player prefab or an enabled player start before Play.";
		return false;
	}
	// A level step ("level|map|arrival|seconds", Kit/Level Transition) loads
	// another map: that map must exist, and the step is this map's way out.
	bool leavesByLevel = false;
	for (const ContentItem& item : e.document.items)
	{
		if (!item.enabled) { continue; }
		for (const auto& line : LevelDesign::Split(item.triggerActions, '\n'))
		{
			const auto args = LevelDesign::Split(line);
			if (args.empty() || args[0] != "level") { continue; }
			std::filesystem::path target;
			if (args.size() < 2 || !args[1].ends_with(".level.json") || !Paths::GetAbsolutePath(args[1], target) || !std::filesystem::exists(target))
			{
				error = item.name + ": the level step's map does not exist: " + (args.size() < 2 ? std::string("(empty)") : args[1]) + ". Use a project path like Game/Content/Maps/L_B1F_Factory.level.json.";
				return false;
			}
			leavesByLevel = true;
		}
	}
	if (world)
	{
		for (const auto& object : world->GetGameObjects())
		{
			const auto* transition = object->IsPendingDestroy() ? nullptr : object->GetComponent<LevelTransitionComponent>();
			if (!transition) { continue; }
			if (!transition->TargetExists())
			{
				error = object->GetName() + ": Level Transition map does not exist: " + (transition->targetLevel.empty() ? std::string("(empty)") : transition->targetLevel) + ". Use a project path like Game/Content/Maps/L_B1F_Factory.level.json.";
				return false;
			}
			leavesByLevel = true;
		}
	}
	// A 1F floor map leaves by loading the next floor (nextLevel or a level step), not by an exit.
	if (requirePlayer && !genericContentMode && mapNextLevel.empty() && !leavesByLevel && std::none_of(e.document.items.begin(), e.document.items.end(),
		[](const ContentItem& item) { return item.enabled && item.kind == ContentKind::Exit; }))
	{
		error = "Place an enabled chapter exit before Play.";
		return false;
	}
	std::unordered_map<std::string, const ContentItem*> expected;
	for (const auto& i : e.original.items)
	{
		if (!i.source.empty())
		{
			expected[i.source] = &i;
		}
	}
	std::unordered_set<const GameObject*> removed;
	std::size_t extraBodies = 0;
	for (const auto& i : e.document.items)
	{
		if (!i.source.empty())
		{
			auto b = expected.find(i.source);
			if (b == expected.end() || b->second->kind != i.kind)
			{
				error = "Unknown or incompatible base item: " + i.source;
				return false;
			}
			expected.erase(b);
			if (!ContentPlacementEnabled(e, i))
			{
				if (auto b = e.bases.find(i.source); b != e.bases.end())
				{
					if (auto* root = world->FindGameObject(b->second.object))
					{
						for (auto* node : Tree(*root))
						{
							removed.insert(node);
						}
					}
				}
			}
		}
		if (!i.templateSource.empty())
		{
			const auto source = std::find_if(e.original.items.begin(), e.original.items.end(), [&](const ContentItem& entry)
											 { return entry.source == i.templateSource; });
			const auto binding = e.bases.find(i.templateSource);
			if (source == e.original.items.end() || source->kind != i.kind || binding == e.bases.end())
			{
				error = "Unknown copy template: " + i.templateSource;
				return false;
			}
			if (i.enabled)
			{
				if (GameObject* root = world->FindGameObject(binding->second.object))
				{
					for (GameObject* node : Tree(*root))
					{
						if (CountsTowardPhysicsBudget(*node))
						{
							++extraBodies;
						}
					}
				}
			}
		}
		if (!i.enabled)
		{
			continue;
		}
		if (IsContentKey(i) && i.source.empty())
		{
			error = "Quest key copies are not supported.";
			return false;
		}
		if ((i.templateSource.empty() ? i.source : i.templateSource).starts_with("Hide table#") || IsContentKey(i) || IsContentDoor(i))
		{
			const auto& initial = e.bases.at(i.templateSource.empty() ? i.source : i.templateSource).initial;
			const auto& q = i.transform.rotation;
			const float invalidRotation = std::abs(q.x) + std::abs(q.z) + (IsContentDoor(i) ? 0.0f : std::abs(q.y));
			if ((i.transform.scale - initial.scale).Length() > 0.001f || invalidRotation > 0.00001f)
			{
				error = std::string(IsContentDoor(i) ? "Gate supports translation and yaw only: " : "This gameplay placement supports translation only: ") + i.name;
				return false;
			}
		}
		if ((i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart) && ((i.transform.scale - Vector3{1, 1, 1}).Length() > 0.001f || std::abs(i.transform.rotation.x) + std::abs(i.transform.rotation.z) > 0.00001f))
		{
			error = "Start markers use position and yaw only: " + i.name;
			return false;
		}
		if (i.kind == ContentKind::Traversal && (i.order > 2 || (i.transform.scale - Vector3{1, 1, 1}).Length() > 0.001f || std::abs(i.transform.rotation.x) + std::abs(i.transform.rotation.y) + std::abs(i.transform.rotation.z) > 0.00001f))
		{
			error = "Traversal links use translation, endpoint offset and kind 0/1/2 only: " + i.name;
			return false;
		}
		const auto& q = i.transform.rotation;
		// Yaw only, in 90-degree steps: (0,0,0,1), (0,±.707,0,.707) or (0,1,0,0).
		const bool rightAngleYaw = std::abs(q.x) + std::abs(q.z) < 0.00001f &&
			(std::abs(q.y) < 0.00001f || std::abs(std::abs(q.y) - std::sqrt(0.5f)) < 0.001f || std::abs(std::abs(q.y) - 1) < 0.00001f);
		if (i.kind == ContentKind::Ground && !rightAngleYaw)
		{
			error = "Ground regions turn only in 90-degree steps of yaw (the slope then runs along world x or z): " + i.name;
			return false;
		}
		if ((i.behavior == ContentBehavior::Door || i.behavior == ContentBehavior::Hiding) && !i.collision)
		{
			error = "Door/hiding space requires Gameplay collision: " + i.name;
			return false;
		}
		const std::string& baseSource = i.source.empty() ? i.templateSource : i.source;
		const bool builtInPrototypeProp = i.behavior >= ContentBehavior::EvacuationMap && !baseSource.empty() && !i.collision
			&& std::any_of(e.original.items.begin(), e.original.items.end(), [&](const auto& original)
				{ return original.source == baseSource && original.behavior >= ContentBehavior::EvacuationMap; });
		if (i.behavior != ContentBehavior::None && !builtInPrototypeProp
			&& (!baseSource.empty() || (i.kind != ContentKind::Model && i.kind != ContentKind::Box)))
		{
			error = "Attach gameplay to a standalone model or box: " + i.name;
			return false;
		}
		if (!i.visualAsset.empty() && (!Paths::FindDiskPath(i.visualAsset) || !AssetManager::Get().LoadPrefab(i.visualAsset)))
		{
			error = "Missing replacement model: " + i.visualAsset;
			return false;
		}
		for (const auto* path : {&i.doorOpenWav, &i.doorCloseWav, &i.sound.wav})
		{
			if (path->empty()) { continue; }
			const auto clip = AssetManager::Get().LoadAudioClip(*path);
			if (!clip || clip->GetChannelCount() != 1)
			{
				error = "Cannot load mono WAV for " + i.name + ": " + *path;
				return false;
			}
		}
		if ((i.kind == ContentKind::Model || i.kind == ContentKind::Sound) && (i.asset.empty() || !Paths::FindDiskPath(i.asset)))
		{
			error = "Missing asset: " + i.asset;
			return false;
		}
		if (i.kind == ContentKind::Model && !AssetManager::Get().LoadPrefab(i.asset))
		{
			error = "Could not load model/prefab: " + i.asset;
			return false;
		}
	}
	if (!expected.empty())
	{
		error = "Scene is missing base items; use Enabled/Delete to remove them.";
		return false;
	}
	std::size_t bodies = extraBodies;
	for (const auto& o : world->GetGameObjects())
	{
		if (CountsTowardPhysicsBudget(*o) && !removed.contains(o.get()))
		{
			++bodies;
		}
		// Interaction triggers start off; InteractionOverlaps switches on the near ones.
		else if (InteractionTrigger::IsTriggerObject(*o))
		{
			InteractionTrigger::SetOn(*o->GetComponent<BoxColliderComponent>(), false);
		}
	}
	if (bodies > 64)
	{
		error = "Physics budget exceeded: " + std::to_string(bodies) + " / 64 bodies. Remove collision from decorations or delete unused colliders.";
		return false;
	}
	if (!requirePlayer)
	{
		error.clear();
		return true;
	}
	GameplaySpace candidate;
	ComposeContentGameplaySpace(e, candidate);
	for (const auto& i : e.document.items)
	{
		if (!i.enabled)
		{
			continue;
		}
		if (i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart || i.kind == ContentKind::Checkpoint || i.kind == ContentKind::Patrol || i.kind == ContentKind::Exit)
		{
			const auto p = i.kind == ContentKind::Checkpoint ? i.transform.ToMatrix().TransformPoint(i.respawnOffset) : i.transform.position;
			const auto ground = candidate.GroundHeight(p, p.y);
			const bool monster = i.kind == ContentKind::MonsterStart || i.kind == ContentKind::Patrol;
			// Starts are snapped onto the floor at Play (see ApplyContentScene), so a
			// start dropped a little above or below the floor still works.
			const bool snaps = i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart;
			const float radius = monster ? 28.0f : config.playerRadius;
			const float height = monster ? 296.0f : config.playerHeight;
			const auto cm = [](float v) { char text[32]; std::snprintf(text, sizeof(text), "%.1f", v); return std::string(text); };
			const std::string at = " at (" + cm(p.x) + ", " + cm(p.y) + ", " + cm(p.z) + ")";
			if (!ground)
			{
				error = i.name + ": no floor" + at + ". Move it over a floor with collision (floors are found within 25 cm of its Y).";
				return false;
			}
			if (!snaps && std::abs(*ground - p.y) > 1)
			{
				error = i.name + ": not on the floor" + at + ". Set its Y to " + cm(*ground) + ".";
				return false;
			}
			if (!candidate.IsFree({p.x, *ground, p.z}, radius, height))
			{
				error = i.name + ": overlaps a wall or obstacle" + at + ". It needs " + cm(radius) + " cm of free space around it and " + cm(height) + " cm above the floor; move it away from walls and furniture.";
				return false;
			}
		}
	}
	// A passage moves the player between its two points: both must stand on a
	// floor, or the player is placed under the map. Points are local to the
	// passage's function node, so resizing the node must move them too.
	for (const auto& i : e.document.items)
	{
		if (!i.enabled || i.behavior != ContentBehavior::Passage) { continue; }
		const auto matrix = i.transform.ToMatrix();
		for (const auto& [label, local] : {std::pair{"entry", i.entryPoint}, std::pair{"exit", i.exitPoint}})
		{
			const auto p = matrix.TransformPoint(local);
			const auto ground = candidate.GroundHeight(p, p.y);
			if (!ground || std::abs(*ground - p.y) > 25)
			{
				char text[200];
				std::snprintf(text, sizeof(text), ": passage %s point (%.1f, %.1f, %.1f) is not on a floor%s. Set its local Y so it lands on the floor (-function node Y).",
					label, p.x, p.y, p.z, ground ? (" (floor at " + std::to_string(int(std::lround(*ground))) + ")").c_str() : "");
				error = i.name + text;
				return false;
			}
		}
	}
	error.clear();
	return true;
}
std::string BabyDollApplication::CheckpointPath() const
{
	return "Binaries/BabyDollSave/map-prototype-" + contentScene->contentRevision + ".json";
}
void BabyDollApplication::CheckContentCheckpoints()
{
	if (!contentScene || player->GetMode() != PlayerMode::Moving)
	{
		return;
	}
	for (const auto& i : contentScene->document.items)
	{
		if (i.kind != ContentKind::Checkpoint || !i.enabled || contentScene->activatedCheckpoints.contains(i.id))
		{
			continue;
		}
		Matrix4x4 inverse;
		if (!i.transform.ToMatrix().GetAffineInverse(inverse))
		{
			continue;
		}
		const auto p = inverse.TransformPoint(player->GetPosition());
		if (std::abs(p.x) > i.halfExtents.x || std::abs(p.y) > i.halfExtents.y || std::abs(p.z) > i.halfExtents.z)
		{
			continue;
		}
		const auto respawn = i.transform.ToMatrix().TransformPoint(i.respawnOffset);
		const auto ground = space.GroundHeight(respawn, respawn.y);
		if (!ground || std::abs(*ground - respawn.y) > 1 || !space.IsFree(respawn, config.playerRadius, config.playerHeight))
		{
			continue;
		}
		contentScene->activatedCheckpoints.insert(i.id);
		SaveCheckpoint(false);
		checkpoint.playerPosition = respawn;
		checkpoint.checkpointID = i.id;
		// v5 4.14·8.7: SpawnFacing decides the respawn view; -1 keeps the object's rotation.
		checkpoint.facingYaw = i.spawnFacing >= 0.0f ? i.spawnFacing : i.transform.rotation.ToEulerAngles().yaw;
		// SaveCheckpoint captures progress first; write the authored respawn rather than the trigger entry position.
		checkpoint.contentRevision = contentScene->contentRevision;
		std::filesystem::path path;
		if (Paths::GetAbsolutePath(CheckpointPath(), path) && checkpointWriter)
		{
			checkpointWriter->Save(path, checkpoint);
		}
		break;
	}
}
void BabyDollApplication::StopContentAudio()
{
	if (!contentScene)
	{
		return;
	}
	AudioSystem* system = world ? world->GetAudioSystem() : nullptr;
	for (auto& [key, id] : contentScene->sounds)
	{
		if (id && system)
		{
			system->StopSound(*id);
		}
	}
	contentScene->sounds.clear();
}
void BabyDollApplication::UpdateContentAudio()
{
	if (!contentScene)
	{
		return;
	}
	// 발전기·컨베이어 제어판 같은 시나리오 창은 마우스를 풀지만 게임은 계속 돈다.
	// 그동안에도 배치한 환경음은 들려야 한다(지도처럼 게임을 멈추는 창은 제외).
	const bool scenarioWindow = levelScenario && !levelScenario->readID.empty() && !ScenarioMapPaused();
	if (paused || inspect || (!captured && !scenarioWindow) || progress.stage == EscapeStage::Cleared)
	{
		StopContentAudio();
		return;
	}
	// 맵에 배치한 소리라 AudioComponent처럼 World의 AudioSystem과 묶음으로 재생한다.
	AudioSystem* system = world ? world->GetAudioSystem() : nullptr;
	if (!system)
	{
		return;
	}
	for (const auto& i : contentScene->document.items)
	{
		if (i.enabled && i.kind == ContentKind::Sound && !i.asset.empty())
		{
			auto found = contentScene->sounds.find(i.id);
			// 작동 조건(activationCondition)이 있는 환경음은 조건이 참인 동안만 난다
			// (예: !power = 끊어진 전선을 잇기 전까지 스파크). 거짓이 되면 끄고 다시 참이 되면 새로 튼다.
			if (!i.activationCondition.empty() && levelScenario && !ScenarioCondition(i.activationCondition))
			{
				if (found != contentScene->sounds.end())
				{
					if (found->second) { system->StopSound(*found->second); }
					contentScene->sounds.erase(found);
				}
				continue;
			}
			if (found != contentScene->sounds.end())
			{
				if (found->second)
				{
					system->SetSoundLocation(*found->second, i.transform.position);
					// 설정의 효과음 볼륨을 재생 중에도 따른다.
					system->SetSoundVolume(*found->second, i.volume * audio.GetEffectsVolume());
				}
				continue;
			}
			if (auto clip = AssetManager::Get().LoadAudioClip(i.asset))
			{
				contentScene->sounds[i.id] = system->PlaySoundAtLocation(clip, i.transform.position,
					{ .volume = i.volume * audio.GetEffectsVolume(), .isLooping = i.looping, .group = world->GetSoundGroup() },
					{ .minDistanceCm = i.minDistance, .maxDistanceCm = i.maxDistance });
			}
		}
	}
}

void BabyDollApplication::BuildContentGameplay()
{
	auto& e = *contentScene;
	std::array<bool, 65536> usedPickupIDs{};
	for (const auto& item : e.document.items)
	{
		if (item.behavior == ContentBehavior::Key) { usedPickupIDs[item.keyID] = true; }
		if (item.behavior == ContentBehavior::Door) { usedPickupIDs[item.requiredKeyID] = true; }
	}
	int nextLureID = 65535;
	std::size_t obstacle = e.originalSpace.obstacles.size();
	for (ContentItem item : e.document.items)
	{
		item.transform = ContentWorldTransform(e, item);
		item.enabled = ContentPlacementEnabled(e, item);
		if (!item.enabled)
		{
			continue;
		}
		std::size_t own = static_cast<std::size_t>(-1);
		if (item.source.empty() && !item.templateSource.empty() && item.collision)
		{
			obstacle += e.bases.at(item.templateSource).obstacles.size();
		}
		if (item.source.empty() && item.templateSource.empty() && item.collision && (item.kind == ContentKind::Model || item.kind == ContentKind::Box || item.kind == ContentKind::Obstacle))
		{
			own = obstacle++;
		}
		const auto rootIt = e.runtimeRoots.find(item.id);
		if (rootIt == e.runtimeRoots.end())
		{
			continue;
		}
		GameObject* root = world->FindGameObject(rootIt->second);
		if (!root)
		{
			continue;
		}
		// A Player Start's visualAsset is the player's character, not art for the marker.
		if (item.kind != ContentKind::PlayerStart) { ContentVisual(*world, *root, item); }
		if (!item.visualAsset.empty() && item.kind != ContentKind::PlayerStart)
		{
			for (auto* table : tables)
			{
				if (table->GetGameObject() == root)
				{
					table->customVisual = true;
				}
			}
			if (item.source == "Storage brass key#0" && carriedKeyVisual)
			{
				ContentVisual(*world, *carriedKeyVisual, item);
			}
			if (item.source == "Silver key#0" && secondCarriedKey)
			{
				ContentVisual(*world, *secondCarriedKey, item);
			}
		}
		if (item.behavior == ContentBehavior::None)
		{
			continue;
		}
		ContentGameplayBinding binding;
		binding.item = item;
		if (item.behavior == ContentBehavior::Lure)
		{
			while (usedPickupIDs[nextLureID]) { --nextLureID; }
			binding.item.keyID = nextLureID;
			usedPickupIDs[nextLureID] = true;
		}
		binding.root = root->GetObjectID();
		binding.obstacle = own;
		if (item.behavior == ContentBehavior::Door)
		{
			binding.door = Add<DoorComponent>(*root);
			binding.door->keyID = item.requiredKeyID;
			binding.door->kind = ParseDoorKind(item.doorType);
			binding.door->breakKnocksOverride = item.breakKnockCount;
			binding.door->knockIntervalOverride = item.knockInterval;
			binding.door->useDuration = item.openSeconds;
			binding.door->Restore({item.initiallyLocked && item.requiredKeyID != 0, false, 0});
		}
		if (item.behavior == ContentBehavior::Hiding)
		{
			auto* hide = Add<HideTableComponent>(*root);
			hide->authored = true;
			hide->customVisual = true;
			hide->breakable = item.breakable;
			hide->initialUses = item.hidingUses;
			hide->exitMask = item.hidingExitMask;
			hide->entryMask = item.EffectiveEntryMask();
			// Front-only spots aim the prompt at the entry point (legacy rule).
			hide->entrySideOnly = hide->entryMask == 1;
			hide->center = item.transform.ToMatrix().TransformPoint(item.hidePoint);
			hide->interactionPosition = item.transform.ToMatrix().TransformPoint(item.entryPoint);
			hide->authoredExit = item.transform.ToMatrix().TransformPoint(item.exitPoint);
			hide->interactionRadius = item.interactionRadius;
			hide->obstacleIndex = own;
			hide->Restore({item.hidingUses, false});
			binding.table = static_cast<int>(tables.size());
			tables.push_back(hide);
			tableVisuals.push_back(root);
			deletedTables.push_back(false);
		}
		if (item.behavior == ContentBehavior::Passage)
		{
			TraversalLink link;
			link.kind = static_cast<TraversalKind>(item.passageKind);
			link.start = item.transform.ToMatrix().TransformPoint(item.entryPoint);
			link.end = item.transform.ToMatrix().TransformPoint(item.exitPoint);
			link.width = item.interactionRadius;
			link.cameraPosition = link.start + Vector3{0, 150, -300};
			link.cameraTarget = (link.start + link.end) * 0.5f + Vector3{0, 60, 0};
			link.cameraAlongPassage = true; // camera in line with the doorway, behind the side entered
			if(item.passageFixedCamera){link.authoredFixedCamera=true;link.cameraAlongPassage=false;link.cameraPosition=item.transform.ToMatrix().TransformPoint(item.passageFixedPosition);link.cameraTarget=item.transform.ToMatrix().TransformPoint(item.passageFixedTarget);link.cameraFov=item.passageFixedFov;}
			binding.traversal = static_cast<int>(traversal->links.size());
			traversal->links.push_back(link);
		}
		binding.authored = binding.item; // after the IDs assigned above
		e.gameplay.push_back(binding);
	}
}
Vector3 ContentInteractionPoint(const ContentGameplayBinding& binding, const Vector3& from)
{
	const auto& item = binding.item;
	// A key card is aimed at where it lies: its front point turns and scales
	// with the card and can end up behind a wall (the 1F staff room card).
	if (!binding.door && InteractionVolumes::IsPickupCard(item)) { return item.transform.ToMatrix().TransformPoint(item.collisionOffset); }
	if (!binding.door) { return item.transform.ToMatrix().TransformPoint(item.entryPoint); }
	const float alpha = binding.door->state.opening;
	Transform leaf = item.transform;
	leaf.position = item.transform.ToMatrix().TransformPoint(item.openOffset * alpha);
	leaf.rotation = Quaternion::CreateFromRotationMatrix(
		Matrix4x4::CreateFromQuaternion(item.transform.rotation) *
		Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({0, item.openYaw * alpha, 0})));
	const Matrix4x4 matrix = leaf.ToMatrix();
	// The panel spans its wider horizontal half-extent; stay off its edges,
	// which sit against the frame and walls (they would block line of sight).
	const float span = 0.6f * (std::max)(item.halfExtents.x, item.halfExtents.z);
	const Vector3 half = item.halfExtents.x > item.halfExtents.z ? Vector3{span, 0, 0} : Vector3{0, 0, span};
	const Vector3 a = matrix.TransformPoint(item.entryPoint - half), b = matrix.TransformPoint(item.entryPoint + half);
	const Vector3 ab{b.x - a.x, 0, b.z - a.z};
	const float lengthSq = ab.Dot(ab);
	const float t = lengthSq > 1e-4f ? std::clamp(Vector3{from.x - a.x, 0, from.z - a.z}.Dot(ab) / lengthSq, 0.0f, 1.0f) : 0.5f;
	return a + (b - a) * t;
}
bool ContentInteractionDelegated(const ContentSceneState& scene, const ContentGameplayBinding& binding)
{
	if (!binding.door) { return false; }
	// 배치된 상태(열림/닫힘) 그대로 두는 문. 플레이어가 열고 닫을 수 없고 상호작용 문구도 뜨지 않는다(벨트 하차장).
	if (binding.item.role == "fixedDoor") { return true; }
	if (binding.item.openedBy.empty()) { return false; }
	for (const auto& other : scene.gameplay)
	{
		if (&other != &binding && other.item.enabled && !other.destroyed && other.item.designID == binding.item.openedBy) { return true; }
	}
	return false;
}
int BabyDollApplication::FindContentGameplayInteraction() const
{
	if (!contentScene || player->GetMode() != PlayerMode::Moving)
	{
		return -1;
	}
	int selected = -1;
	float best = -2.0f;
	for (const auto& binding : contentScene->gameplay)
	{
		const auto& item = binding.item;
		if (item.behavior != ContentBehavior::Key && item.behavior != ContentBehavior::Door
			&& item.behavior != ContentBehavior::EvacuationMap && item.behavior != ContentBehavior::Lure && item.behavior != ContentBehavior::Mechanism)
		{
			continue;
		}
		if (binding.acquired || binding.destroyed || ContentInteractionDelegated(*contentScene, binding))
		{
			continue;
		}
		const Vector3 target = ContentInteractionPoint(binding, player->GetPosition());
		Vector3 delta = target - player->GetPosition();
		if (std::abs(delta.y) > 180)
		{
			continue;
		}
		delta.y = 0;
		const float distance = delta.Length();
		if (distance > item.interactionRadius)
		{
			continue;
		}
		const float facing = distance < 30 ? 1.0f : (delta / distance).Dot(PrototypeMath::Direction(orbit->GetYaw()));
		const float score = facing - distance * 0.00001f;
		if (facing < 0.15f || score <= best)
		{
			continue;
		}
		const Vector3 origin = player->GetPosition() + Vector3{0, 60, 0};
		const Vector3 ray = target - origin;
		const float length = ray.Length();
		const std::optional<std::size_t> ignored = binding.obstacle < space.obstacles.size() ? std::optional<std::size_t>{binding.obstacle} : std::nullopt;
		if (length > 1 && space.CameraDistance(origin, ray / length, length, 0, ignored) < length - 5)
		{
			continue;
		}
		best = score;
		selected = static_cast<int>(&binding - contentScene->gameplay.data());
	}
	return selected;
}
bool BabyDollApplication::UseContentGameplay(int hand, int selectedIndex)
{
	const int target = selectedIndex >= 0 ? selectedIndex : FindContentGameplayInteraction();
	if (target < 0)
	{
		return false;
	}
	auto* selected = &contentScene->gameplay[target];
	if(levelScenario)ScenarioEvent("interact",selected->item.designID);
	if (levelScenario && UseScenarioInteraction(*selected)) { return true; }
	// v5 4.7: a key that opens a door is a card key. It goes straight to the
	// card slot, apart from the hand, and is used up on that door.
	const auto opensDoor = [&](int keyID)
	{
		for (const auto& b : contentScene->gameplay)
			if (b.door && b.door->keyID == keyID) { return true; }
		return false;
	};
	if (selected->item.behavior == ContentBehavior::Key && opensDoor(selected->item.keyID))
	{
		if (inventory->TakeCard(selected->item.keyID))
		{
			selected->acquired = true;
			if(levelScenario)ScenarioEvent("pickup",selected->item.designID);
			PlayReplicatedCue("pickup_card", player->GetPosition());
			toast = "카드키를 얻었다"; // QA 1F-01: the object name is the editor's, not for the player
		}
		else { toast = "카드키는 하나만 가질 수 있다."; }
	}
	else if (selected->item.behavior == ContentBehavior::Key || selected->item.behavior == ContentBehavior::Lure)
	{
		if (selected->destroyed || selected->acquired || selected->lureRemaining > 0) { return false; }
		if (inventory->Get(1) > 0 ? SwapHeldItem(*selected) : inventory->Take(selected->item.keyID, hand))
		{
			selected->acquired = true;
			if(levelScenario)ScenarioEvent("pickup",selected->item.designID);
			// 03_Item 줍기: 오리·라디오 같은 유인 아이템은 가방 소리, 배터리·연결 부품은 퓨즈 획득음.
			PlayReplicatedCue(selected->item.behavior == ContentBehavior::Lure ? "pickup_card" : "pickup_fuse", player->GetPosition());
			// 오브젝트 이름(Windup Duck · 기능 등)은 영어라 화면에 쓰지 않고 역할로 한국어 문구를 고른다.
			const auto &role = selected->item.role;
			toast = role == "doll"        ? "태엽 오리를 들었다"
			      : role == "radio"     ? "라디오를 들었다"
			      : role == "battery"   ? "배터리를 들었다"
			      : role == "connector" ? "연결 부품을 들었다"
			                            : "물건을 들었다";
		}
		else
		{
			toast = inventory->Get(1) > 0 ? "아이템을 바꿔 놓을 공간이 없다" : "물건은 하나만 들 수 있다";
		}
	}
	else
	{
		if (!selected->door) { return false; }
		const bool wasLocked = selected->door->state.locked;
		const bool cardFits = inventory->GetCard() > 0 && inventory->GetCard() == selected->door->keyID;
		if (selected->door->Use(cardFits ? inventory->GetCard() : inventory->Get(hand)))
		{
			if (wasLocked && selected->door->keyID > 0) { if (cardFits) { inventory->ConsumeCard(); } else { inventory->Consume(); } }
			const bool opened = selected->door->state.targetOpen;
			objectSounds->Trigger(selected->item.id, "door", opened ? "Open" : "Close", selected->item.transform.position);
			toast = opened ? "문을 열었다" : "문을 닫았다";
		}
		else
		{
			toast = "맞는 카드키가 필요하다";
			PlayReplicatedCue("door_locked", selected->item.transform.position);
		}
	}
	toastTime = 2;
	StepContentGameplay(0);
	return true;
}
bool BabyDollApplication::ReleaseLure()
{
	if (!contentScene) { return false; }
	for (auto& binding : contentScene->gameplay)
	{
		if (binding.item.behavior != ContentBehavior::Lure || !binding.acquired || !inventory->Holds(binding.item.keyID)) { continue; }
		inventory->Consume();
		binding.lurePosition = player->GetPosition();
		binding.lureDirection = PrototypeMath::Direction(orbit->GetYaw());
		if(binding.item.role!="radio")binding.item.transform.rotation=Quaternion::CreateFromEulerAngles({0,orbit->GetYaw(),0});
		binding.lureRemaining = ResolveLure(binding.item).ActiveSeconds();
		binding.lurePlaced = true;
		if (auto* root = world->FindGameObject(binding.root)) { root->SetParent(nullptr); }
		return true;
	}
	return false;
}

// 유리(Glass Tile, 깨진 유리 패치 glassArt) 위에서 움직이는 동안 한 걸음(dollStrideLength)마다
// 유리 밟는 소리를 내고(ObjectSounds의 glass/Step: 스티치가 듣는 반경), 멈추면 소리도 멈춘다.
// 겹친 유리(지하의 타일+패치)는 한 걸음에 한 번만 낸다. 소리가 퍼지는 범위는 노란 링으로 그린다.
void BabyDollApplication::StepGlassWalking(float dt)
{
	if (!contentScene || dt <= 0.0f) { return; }
	const Vector3 position = player->GetPosition();
	const PlayerMode mode = player->GetMode();
	const ContentGameplayBinding* glass = nullptr;
	if (mode == PlayerMode::Moving || mode == PlayerMode::Crawling)
		for (const auto& binding : contentScene->gameplay)
		{
			const auto& item = binding.item;
			if (!item.enabled || binding.destroyed || std::abs(position.y - item.transform.position.y) > 100.0f) { continue; }
			bool on = false;
			if (item.behavior == ContentBehavior::GlassTile)
				on = PrototypeMath::Distance(position, item.transform.position) <= item.interactionRadius;
			else if (item.role == "glassArt")
			{
				// 패치는 기능 오브젝트의 halfExtents 사각형(회전 반영)이다.
				const Vector3 local = Matrix4x4::CreateFromQuaternion(item.transform.rotation.GetInverse()).TransformPoint(position - item.transform.position);
				on = std::abs(local.x) <= item.halfExtents.x * item.transform.scale.x && std::abs(local.z) <= item.halfExtents.z * item.transform.scale.z;
			}
			// 타일이 패치보다 우선이다(타일에는 자기 소리 반경을 따로 줄 수 있다).
			if (on && (!glass || (item.behavior == ContentBehavior::GlassTile && glass->item.behavior != ContentBehavior::GlassTile))) { glass = &binding; }
		}
	Vector3 moved = position - glassLastPosition;
	moved.y = 0.0f;
	glassLastPosition = position;
	if (!glass) { wasOnGlass = false; return; }
	const float distance = wasOnGlass ? PrototypeMath::Length(moved) : 0.0f;
	if (distance > 200.0f) { glassTravel = 0.0f; wasOnGlass = true; return; } // 순간이동(체크포인트 등)
	const float stride = (std::max)(30.0f, config.dollStrideLength);
	// 유리에 막 올라선 걸음은 바로 소리 낸다(밟은 순간).
	if (!wasOnGlass) { glassTravel = player->GetAttemptedSpeed() > 1.0f ? stride : 0.0f; }
	wasOnGlass = true;
	glassTravel += distance;
	const bool moving = distance > 20.0f * dt;
	if (glassTravel >= stride && moving)
	{
		glassTravel = 0.0f;
		const auto sound = GetContentSoundEvent(ContentBehavior::GlassTile);
		const float heard = objectSounds->Trigger(glass->item.id, sound->kind, sound->event, position, (std::max)(player->GetAttemptedSpeed(), 1.0f), &glass->item.sound);
		if (heard > 0.0f)
		{
			glassRingRadius = heard;
			// 걸음 소리 하나에 파동 하나.
			if (objectRings) { objectRings->Show("glass", position, glassRingRadius, 0.35f, false, true); }
		}
	}
	else if (!moving && glassTravel > stride) { glassTravel = stride; }
	if (moving && glassRingRadius > 0.0f && objectRings) { objectRings->Show("glass", position, glassRingRadius, 0.35f, false); }
}

void BabyDollApplication::StepContentGameplay(float dt)
{
	StepGlassWalking(dt);
	if (!contentScene)
	{
		return;
	}
	for (auto& binding : contentScene->gameplay)
	{
		GameObject* root = world->FindGameObject(binding.root);
		if (!root)
		{
			continue;
		}
		const auto& item = binding.item;
		if(!item.enabled)continue;
		Transform transform = item.transform;
		// World items must never retain the hand parent after an inactive drop
		// (table entry/exchange/checkpoint restore), even when acquired is false.
		if ((item.behavior == ContentBehavior::Key || item.behavior == ContentBehavior::Lure) &&
			!(binding.acquired && inventory->Holds(item.keyID)))
		{
			root->SetParent(nullptr);
			binding.carryShown = false;
		}
		if (binding.destroyed && binding.table<0 && !KeepsBrokenArt(item.designID)) { transform.scale = {.00001f, .00001f, .00001f}; }
		// 유리는 StepGlassWalking에서 걸음마다 소리를 낸다.
		if (dt > 0.0f && (item.behavior == ContentBehavior::BreakablePot || item.behavior == ContentBehavior::CymbalToy))
		{
			const auto position = player->GetPosition();
			const bool touching = std::abs(position.y - item.transform.position.y) < 100.0f
				&& PrototypeMath::Distance(position, item.transform.position) <= item.interactionRadius;
			if (touching && !binding.playerTouching && !binding.acquired && player->GetAttemptedSpeed() > 1.0f)
			{
				const float speed = player->GetAttemptedSpeed();
				const auto sound = GetContentSoundEvent(item.behavior);
				objectSounds->Trigger(item.id, sound->kind, sound->event, item.transform.position, speed, &item.sound);
				if (item.behavior == ContentBehavior::BreakablePot) { binding.acquired = true; }
			}
			binding.playerTouching = touching;
		}
		if (item.behavior == ContentBehavior::BreakablePot)
		{
			if (binding.acquired) { transform.scale.y *= 0.12f; }
			if (binding.obstacle < space.obstacles.size()) { space.obstacles[binding.obstacle].enabled = !binding.acquired; }
		}
		if (item.behavior == ContentBehavior::Lure && binding.lureRemaining > 0.0f)
		{
			// Per-lure timing: it walks for distance/speed seconds and sounds
			// between soundStart and soundEnd; it stays active for the longer.
			const LureTuning tuning = ResolveLure(item);
			const float elapsed = (std::max)(0.0f, tuning.ActiveSeconds() - binding.lureRemaining);
			const float step = (std::min)(dt, binding.lureRemaining);
			binding.lureRemaining -= step;
			const float walking = std::clamp((std::min)(elapsed + step, tuning.MoveSeconds()) - elapsed, 0.0f, step);
			if (walking > 0.0f && !(levelScenario && binding.item.role == "radio"))
				binding.lurePosition = LureMotion::Move(space, binding.lurePosition, binding.lureDirection * (tuning.speed * walking), tuning.wallStopAngle);
			transform.position = binding.lurePosition + Vector3{0, 20, 0};
			binding.item.transform.position = transform.position; if (binding.lureRemaining <= 0) { binding.acquired = false; } // v5 4.7.2: a finished, unbroken lure can be picked up and used again
		}
		else if ((item.behavior == ContentBehavior::Key || item.behavior == ContentBehavior::Lure) && binding.acquired)
		{
			const int hand = inventory->Get(0) == item.keyID ? 0 : inventory->Get(1) == item.keyID ? 1
																								   : -1;
			// Where it lay, before it joins the hand (the start of the pick-up move).
			if (!binding.carryShown && hand >= 0) { binding.carryFrom = root->GetComponent<TransformComponent>()->GetWorldTransform(); }
			root->SetParent(hand >= 0 ? GetPlayerHandAnchor(hand) : nullptr);
			if (hand >= 0)
			{
				// 미끼(오리·라디오)는 늘 머리 위에, 다른 물건은 통로를 기어갈 때만 머리 위에 얹는다.
				const bool headCarry=CarriedOnHead(item)||(traversal->GetLink()&&traversal->GetLink()->kind==TraversalKind::Crawl);
				transform.position = headCarry?Vector3{0,item.halfExtents.y,0}:Vector3{0,-32,12};
				transform.rotation = {};
				const float carrySeconds = levelScenario ? levelScenario->Tune("pickupCarrySeconds", 0.35f) : 0.35f;
				if (!binding.carryShown)
				{
					binding.carryShown = true;
					// A checkpoint restore that puts it in the hand does not fly it across the map.
					binding.carryBlend = carrySeconds > 0.0f && PrototypeMath::Length(binding.carryFrom.position - player->GetPosition()) < 500.0f ? carrySeconds : 0.0f;
				}
				if(item.role=="radio"&&camera){auto* anchor=GetPlayerHandAnchor(hand);if(anchor){const auto parent=anchor->GetComponent<TransformComponent>()->GetWorldTransform();const auto eye=camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();const auto direction=eye-parent.ToMatrix().TransformPoint(transform.position);Matrix4x4 inverse;if(Matrix4x4::CreateFromQuaternion(parent.rotation).GetAffineInverse(inverse)){const auto wanted=Quaternion::CreateFromEulerAngles({0,std::atan2(direction.x,direction.z)*57.2957795f,0});transform.rotation=Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(wanted)*inverse);}}}
			}
			else if (!binding.lurePlaced)
			{
				// A placed lure can stay acquired while its movement and sound are stopped.
				transform.scale = {0.00001f, 0.00001f, 0.00001f};
			}
			// Pick-up move: from where it lay to the hand/head pose above, eased,
			// in world space (the hand keeps moving), then back into the hand's frame.
			if (hand >= 0 && binding.carryBlend > 0.0f)
			{
				const float carrySeconds = levelScenario ? (std::max)(0.01f, levelScenario->Tune("pickupCarrySeconds", 0.35f)) : 0.35f;
				binding.carryBlend = (std::max)(0.0f, binding.carryBlend - dt);
				float k = std::clamp(1.0f - binding.carryBlend / carrySeconds, 0.0f, 1.0f);
				k = k * k * (3.0f - 2.0f * k);
				const auto *anchor = GetPlayerHandAnchor(hand)->GetComponent<TransformComponent>();
				const Matrix4x4 parent = anchor->GetWorldMatrix();
				Matrix4x4 inverse, inverseRotation;
				if (parent.GetAffineInverse(inverse) &&
					Matrix4x4::CreateFromQuaternion(anchor->GetWorldTransform().rotation).GetAffineInverse(inverseRotation))
				{
					const Vector3 target = parent.TransformPoint(transform.position);
					transform.position = inverse.TransformPoint(Vector3::Lerp(binding.carryFrom.position, target, k));
					const Quaternion fromLocal = Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(binding.carryFrom.rotation) * inverseRotation);
					transform.rotation = Quaternion::Slerp(fromLocal, transform.rotation, k);
				}
			}
		}
		if (binding.door)
		{
			bool occupied = false;
			if (binding.obstacle < space.obstacles.size())
			{
				const auto& ob = space.obstacles[binding.obstacle];
				const auto p = player->GetPosition();
				float px, pz;
				ob.ToFootprint(p.x, p.z, px, pz);
				const float dx = px - std::clamp(px, ob.FootprintLowX(), ob.FootprintHighX()), dz = pz - std::clamp(pz, ob.FootprintLowZ(), ob.FootprintHighZ());
				occupied = p.y + config.playerHeight > ob.minimum.y && p.y < ob.maximum.y && dx * dx + dz * dz < config.playerRadius * config.playerRadius;
			}
			binding.door->Step(dt, occupied);
			const float alpha = binding.door->state.opening;
			if (item.leafOpenYaw != 0.0f && !binding.destroyed && alpha != binding.leafShown)
			{
				// Closed: back to rest and forget the side, so the next opening swings away from the player again.
				binding.leafSide = alpha <= 0.0f ? (PoseDoorLeaves(*root, 0.0f, item.leafOpenYaw, 1.0f, {}), 0.0f)
					: PoseDoorLeaves(*root, alpha, item.leafOpenYaw, binding.leafSide, player->GetPosition() + Vector3{0, 100, 0});
				binding.leafShown = alpha;
			}
			transform.position = item.transform.ToMatrix().TransformPoint(item.openOffset * alpha);
			transform.rotation = Quaternion::CreateFromRotationMatrix(
				Matrix4x4::CreateFromQuaternion(item.transform.rotation) *
				Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({0, item.openYaw * alpha, 0})));
			if (binding.obstacle < space.obstacles.size())
			{
				space.obstacles[binding.obstacle].enabled = !binding.door->IsPassable();
			}
		}
		if (binding.table >= 0)
		{
			// Smash stages: intact, damaged after the first strike, debris once
			// broken. Art placed in the hiding spot's stage slots is swapped in;
			// an empty slot keeps the table art with a stand-in tilt.
			const int stage = tables[binding.table]->VisualStage();
			if (stage != binding.tableStage)
			{
				binding.tableStageArt = HideTableStages::Apply(*root, stage, binding.tableStage >= 0 && binding.tableStage < stage);
				binding.tableStage = stage;
			}
			if (stage > 0 && !binding.tableStageArt)
			{
				const bool broken = stage == 2;
				if (broken) { transform.position.y -= item.halfExtents.y*.5f; }
				const float tilt=std::atan2(item.halfExtents.y,(std::max)(item.halfExtents.x,item.halfExtents.z))*57.2957795f*(broken?1.f:.15f);
				transform.rotation=Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(item.transform.rotation)*Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({0,0,tilt})));
			}
		}
		if (binding.table >= 0 && tables[binding.table]->IsBroken())
		{
			if(binding.obstacle<space.obstacles.size())space.obstacles[binding.obstacle].enabled=false;
		}
		root->GetComponent<TransformComponent>()->SetTransform(transform);
		if(item.behavior==ContentBehavior::Lure){
			const bool held=inventory->Holds(item.keyID)&&binding.acquired;
			if(held)binding.lurePlaced=false;
			const LureTuning tuning=ResolveLure(item);
			const bool walking=binding.lureRemaining>0&&!binding.destroyed&&tuning.ActiveSeconds()-binding.lureRemaining<tuning.MoveSeconds();
			if(auto* lightObject=GameRig::FindPart(root,"LureLight"))if(auto* light=lightObject->GetComponent<SpotLightComponent>()){
				if(item.role=="radio")light->SetEnabled(!binding.destroyed&&(held||binding.lureRemaining>0||(levelScenario&&item.designID=="radio.target"&&(levelScenario->Flag("radio.static")||levelScenario->Flag("radio.broadcast")))));
				else{
					// Off in the hand; once put down it lights the floor ahead of the lure while it still runs
					// (QA INT-04: a spent duck goes dark).
					light->SetEnabled(!binding.destroyed&&!held&&binding.lurePlaced&&binding.lureRemaining>0);
					lightObject->GetComponent<TransformComponent>()->SetRotation({45.f,0,0});
				}
			}
			// The rocking pivot: the blockout's art child, or "Art (replaceable)" in art-based lures (duck).
			GameObject* art=GameRig::FindPart(root,"Art readable blockout (replaceable)");if(!art)art=GameRig::FindPart(root,"Art (replaceable)");
			if(art){
				if(!binding.lureArtRestPose)binding.lureArtRestPose=art->GetComponent<TransformComponent>()->GetTransform();
				auto pose=*binding.lureArtRestPose;
				if(walking&&item.role!="radio"){
					const float stride=(std::max)(item.halfExtents.x*2,1.f),phase=gameTime*tuning.speed/stride*6.2831853f;
					const float rock=std::atan2(item.halfExtents.y,stride)*57.2957795f*.1f*std::sin(phase);
					pose.rotation=Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(pose.rotation)*Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({0,0,rock})));
				}
				art->GetComponent<TransformComponent>()->SetTransform(pose);
			}
		}
	}
}
void BabyDollApplication::ResetContentGameplay()
{
	if (!contentScene)
	{
		return;
	}
	for (auto& binding : contentScene->gameplay)
	{
		// QA 1F-10: a new run (or delete progress / restore) starts from the placed
		// pose, not where play last left the item. Enabled is the scenario's (enable op).
		const bool enabled = binding.item.enabled;
		binding.item = binding.authored;
		binding.item.enabled = enabled;
		binding.acquired = false;
		binding.destroyed = false;
		binding.tableStage = -1;
		binding.playerTouching = false;
		binding.lureRemaining = 0.0f;
		binding.lurePlaced = false;
		if (binding.item.behavior == ContentBehavior::BreakablePot && binding.obstacle < space.obstacles.size())
			space.obstacles[binding.obstacle].enabled = true;
		if (auto* root = world->FindGameObject(binding.root))
		{
			root->SetParent(nullptr);
		}
		if (binding.door)
		{
			binding.door->Restore({binding.item.initiallyLocked && binding.item.requiredKeyID != 0, false, 0});
		}
	}
	StepContentGameplay(0);
}
std::vector<ContentGameplaySnapshot> BabyDollApplication::CaptureContentGameplay() const
{
	std::vector<ContentGameplaySnapshot> states;
	if (!contentScene)
	{
		return states;
	}
	for (const auto& binding : contentScene->gameplay)
	{
		ContentGameplaySnapshot state;
		state.id = binding.item.id;
		state.acquired = binding.acquired;
		state.destroyed = binding.destroyed;
		state.worldPosition = binding.item.transform.position;
		state.lurePosition = binding.lurePosition;
		state.lureDirection = binding.lureDirection;
		state.lureRemaining = binding.lureRemaining;
		state.lurePlaced = binding.lurePlaced;
		if (binding.door)
		{
			state.door = binding.door->state;
		}
		if (binding.table >= 0)
		{
			state.hiding = tables[binding.table]->Capture();
		}
		states.push_back(state);
	}
	return states;
}
void BabyDollApplication::RestoreContentGameplay(const std::vector<ContentGameplaySnapshot>& states)
{
	if (!contentScene)
	{
		return;
	}
	ResetContentGameplay();
	for (auto& binding : contentScene->gameplay)
	{
		for (const auto& state : states)
		{
			if (binding.item.id == state.id)
			{
				binding.acquired = state.acquired;
				binding.destroyed = state.destroyed; binding.item.transform.position = state.worldPosition;
				if (binding.item.behavior == ContentBehavior::Lure)
				{
					binding.lurePosition = state.lurePosition;
					binding.lureDirection = state.lureDirection;
					binding.lureRemaining = state.lureRemaining;
					binding.lurePlaced = state.lurePlaced;
				}
				if (binding.door)
				{
					binding.door->Restore(state.door);
				}
				if (binding.table >= 0)
				{
					tables[binding.table]->Restore(state.hiding);
				}
			}
		}
	}
	StepContentGameplay(0);
}
