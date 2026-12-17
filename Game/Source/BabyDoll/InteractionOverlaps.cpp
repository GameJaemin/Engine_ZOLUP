#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include "InteractionTrigger.h"
#include "GameRig.h"
#include "PrototypeMapComponent.h"
#include "Component/BoxColliderComponent.h"
#include "SceneryCollision.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace
{
// World cm around an engine trigger inside which it holds a physics body.
constexpr float NearMargin = 200.0f;
// Non-scenery physics bodies allowed before a nearby trigger is left off. The
// engine World holds 4096 Jolt bodies (JoltPhysicsScene MaxBodies); keep a
// wide margin for bodies other systems create. The old cap of 56 (from the
// 64-body engine) was reached by Level_Main (1F + B1F scenario triggers), so
// interaction triggers the player walked up to never switched on.
constexpr std::size_t TriggerBodyBudget = 3584;
bool NearTrigger(const GameObject& owner, const BoxColliderComponent& box, const Vector3& player)
{
	const auto* transform = owner.GetComponent<TransformComponent>();
	if (!transform) return false;
	const auto world = transform->GetWorldTransform();
	Matrix4x4 inverse;
	if (!world.ToMatrix().GetAffineInverse(inverse)) return false;
	const Vector3 local = inverse.TransformPoint(player) - box.GetLocalCenter();
	const Vector3 half = box.GetLocalHalfExtents();
	const auto reach = [](float h, float s) { return h + NearMargin / (std::max)(std::abs(s), .001f); };
	return std::abs(local.x) <= reach(half.x, world.scale.x) && std::abs(local.y) <= reach(half.y, world.scale.y) &&
		std::abs(local.z) <= reach(half.z, world.scale.z);
}
}

struct InteractionOverlaps::Impl
{
	World& world;
	struct State { ObjectID probe; std::set<std::string> touching; };
	// engine: an authored trigger collider whose overlap events alone decide.
	struct Sensor { ObjectID owner; BoxColliderComponent* component; ContentItem item; bool owned; bool engine; };
	std::shared_ptr<State> state = std::make_shared<State>();
	std::vector<Sensor> sensors;
	explicit Impl(World& w) : world(w) {}
};
InteractionOverlaps::InteractionOverlaps(World& world) : impl(std::make_unique<Impl>(world)) {}
InteractionOverlaps::~InteractionOverlaps()
{
	impl->state.reset();
	for (const auto& sensor : impl->sensors)
		if (auto* owner = impl->world.FindGameObject(sensor.owner); owner && sensor.owned)
		{
			sensor.component->UnregisterStaticBody();
			owner->RemoveComponent(sensor.component);
		}
}
bool InteractionOverlaps::Initialize(const ContentDocument& document, const std::unordered_map<std::string, ObjectID>& placed, ObjectID probeID)
{
	auto* probe = impl->world.FindGameObject(probeID);
	if (!probe) { Log::Write(LogLevel::Error,"InteractionBoxes","플레이어 겹침 프로브 없음"); return false; }
	impl->state->probe = probe->GetObjectID();
	for (const auto& item : document.items)
	{
		if (!InteractionVolumes::IsTarget(item)) continue;
		const auto found = placed.find(item.id);
		GameObject* root = found == placed.end() ? nullptr : impl->world.FindGameObject(found->second);
		// In native maps the binding root can be the authored placement itself.
		if(!root) for(const auto& object:impl->world.GetGameObjects())
			if(auto* p=object->GetComponent<PrototypePlacementComponent>();p&&p->DesignID()==item.designID){root=object.get();break;}
		if (!root) { Log::Write(LogLevel::Error,"InteractionBoxes","배치 루트 없음: "+item.name+" / "+item.id); return false; }
		const std::weak_ptr<Impl::State> weak=impl->state;
		const auto bind=[&](BoxColliderComponent& box)
		{
			box.BindBeginOverlap([weak,id=item.id](const OverlapInfo& info){
				if(auto s=weak.lock();s&&info.otherGameObject.GetObjectID()==s->probe)s->touching.insert(id);
			});
			box.BindEndOverlap([weak,id=item.id](const OverlapInfo& info){
				if(auto s=weak.lock();s&&info.otherGameObject.GetObjectID()==s->probe)s->touching.erase(id);
			});
		};
		// A placement with an authored engine trigger collider: its overlap
		// events are the whole reach test. Its box is never resized here; it is
		// only switched on near the player so far triggers hold no physics body.
		if (auto* trigger = InteractionTrigger::Find(*root))
		{
			if (!InteractionTrigger::IsPlayTrigger(*trigger)) { Log::Write(LogLevel::Error,"InteractionBoxes","상호작용 트리거는 Pawn과 Overlap이고 막는 응답이 없어야 함: "+item.name); return false; }
			bind(*trigger);
			InteractionTrigger::SetOn(*trigger,false);
			impl->sensors.push_back({root->GetObjectID(),trigger,item,false,true});
			continue;
		}
		auto boxes = InteractionVolumes::Boxes(item);
		Vector3 low = boxes.front().center - boxes.front().half, high = boxes.front().center + boxes.front().half;
		for (const auto& box : boxes)
		{
			auto a = box.center - box.half, b = box.center + box.half;
			low = {(std::min)(low.x,a.x),(std::min)(low.y,a.y),(std::min)(low.z,a.z)};
			high = {(std::max)(high.x,b.x),(std::max)(high.y,b.y),(std::max)(high.z,b.z)};
		}
		auto* collider = root->GetComponent<BoxColliderComponent>();
		// Existing authored blocking colliders must never be repurposed.
		if (collider) { Log::Write(LogLevel::Error,"InteractionBoxes","배치 루트에 기존 콜라이더가 있음: "+item.name+" / "+root->GetName()); return false; }
		auto sensor = std::make_unique<BoxColliderComponent>();
		sensor->SetCollisionPreset("NoCollision");
		sensor->SetCollisionChannel(CollisionChannel::WorldDynamic);
		for (std::size_t c=0;c<MaxCollisionChannelCount;++c)
		{
			auto channel=static_cast<CollisionChannel>(c);
			if (CollisionProfile::Get().IsChannelDefined(channel))
				sensor->SetResponseToChannel(channel, CollisionResponse::Ignore);
		}
		if (!sensor->SetLocalBox((low+high)*.5f,(high-low)*.5f)) { Log::Write(LogLevel::Error,"InteractionBoxes","잘못된 센서 크기: "+item.name); return false; }
		bind(*sensor);
		collider=static_cast<BoxColliderComponent*>(root->AddComponent(std::move(sensor)));
		if (!collider) { Log::Write(LogLevel::Error,"InteractionBoxes","센서 컴포넌트 추가 실패: "+item.name); return false; }
		impl->sensors.push_back({root->GetObjectID(),collider,item,true,false});
	}
	return true;
}
void InteractionOverlaps::Synchronize(const Vector3& player)
{
	// Exact OBB narrow phase reconciles the callback cache after teleport/checkpoint
	// and after movement, before the next physics step. No radius/facing gate.
	for (auto& sensor : impl->sensors)
	{
		if (sensor.engine) continue;
		if(auto* owner=impl->world.FindGameObject(sensor.owner))sensor.item.transform=owner->GetComponent<TransformComponent>()->GetWorldTransform();
		const bool inside=InteractionVolumes::Contains(sensor.item,player);
		if (inside) impl->state->touching.insert(sensor.item.id);
		else {
			impl->state->touching.erase(sensor.item.id);
			sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Ignore);
			sensor.component->UnregisterStaticBody();
		}
	}
	// All authored OBBs remain authoritative, but only nearby sensors consume
	// physics bodies, within TriggerBodyBudget.
	// Map art colliders (SceneryCollision: walls, floors, props) are static
	// level geometry, like the old Kit boxes they replaced; they do not take
	// the trigger allowance, or no interaction trigger could ever switch on.
	std::size_t bodies=0;
	// 매 프레임 도는 곳이라 월드 전체 대신 World의 콜라이더 목록(파생 타입 포함)을 훑는다.
	for(const ColliderComponent* collider:impl->world.GetComponentsOfType<ColliderComponent>())
		if((collider->HasStaticBody()||collider->HasDynamicBody())&&!SceneryCollision::IsScenery(*collider->GetGameObject()))++bodies;
	// Engine triggers hold a body only while the player is within NearMargin of
	// the authored box. Membership itself still comes only from overlap events.
	for(auto& sensor:impl->sensors)
	{
		if(!sensor.engine)continue;
		auto* owner=impl->world.FindGameObject(sensor.owner);
		const bool near=owner&&NearTrigger(*owner,*sensor.component,player);
		const bool on=sensor.component->GetResponseToChannel(CollisionChannel::Pawn)==CollisionResponse::Overlap;
		if(!near&&on)
		{
			if(sensor.component->HasStaticBody()&&bodies>0)--bodies;
			InteractionTrigger::SetOn(*sensor.component,false);
			impl->state->touching.erase(sensor.item.id);
		}
		else if(near&&!on&&bodies<TriggerBodyBudget)
		{
			InteractionTrigger::SetOn(*sensor.component,true);
			if(sensor.component->SyncStaticBody())++bodies;
			else InteractionTrigger::SetOn(*sensor.component,false);
		}
	}
	for(const auto& sensor:impl->sensors)if(!sensor.engine&&impl->state->touching.contains(sensor.item.id)&&!sensor.component->HasStaticBody()&&bodies<TriggerBodyBudget)
	{
		sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Overlap);
		if(sensor.component->SyncStaticBody())++bodies;
		else { sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Ignore);sensor.component->UnregisterStaticBody(); }
	}
}
bool InteractionOverlaps::Contains(const std::string& id) const { return impl->state->touching.contains(id); }

