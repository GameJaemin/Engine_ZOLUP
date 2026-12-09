#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include "GameRig.h"
#include "PrototypeMapComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "Core/Log.h"
#include <algorithm>
#include <set>
#include <vector>

struct InteractionOverlaps::Impl
{
	World& world;
	struct State { ObjectID probe; std::set<std::string> touching; };
	struct Sensor { ObjectID owner; BoxColliderComponent* component; ContentItem item; bool owned; };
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
		const std::weak_ptr<Impl::State> weak=impl->state;
		sensor->BindBeginOverlap([weak,id=item.id](const OverlapInfo& info){
			if(auto s=weak.lock();s&&info.otherGameObject.GetObjectID()==s->probe)s->touching.insert(id);
		});
		sensor->BindEndOverlap([weak,id=item.id](const OverlapInfo& info){
			if(auto s=weak.lock();s&&info.otherGameObject.GetObjectID()==s->probe)s->touching.erase(id);
		});
		collider=static_cast<BoxColliderComponent*>(root->AddComponent(std::move(sensor)));
		if (!collider) { Log::Write(LogLevel::Error,"InteractionBoxes","센서 컴포넌트 추가 실패: "+item.name); return false; }
		impl->sensors.push_back({root->GetObjectID(),collider,item,true});
	}
	return true;
}
void InteractionOverlaps::Synchronize(const Vector3& player)
{
	// Exact OBB narrow phase reconciles the callback cache after teleport/checkpoint
	// and after movement, before the next physics step. No radius/facing gate.
	for (auto& sensor : impl->sensors)
	{
		if(auto* owner=impl->world.FindGameObject(sensor.owner))sensor.item.transform=owner->GetComponent<TransformComponent>()->GetWorldTransform();
		const bool inside=InteractionVolumes::Contains(sensor.item,player);
		if (inside) impl->state->touching.insert(sensor.item.id);
		else {
			impl->state->touching.erase(sensor.item.id);
			sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Ignore);
			sensor.component->UnregisterStaticBody();
		}
	}
	// The engine currently has 64 Jolt bodies per World. All authored OBBs remain
	// authoritative, but only nearby sensors consume physics bodies. Keep spare
	// capacity for gameplay bodies created by existing systems.
	std::size_t bodies=0;
	for(const auto& o:impl->world.GetGameObjects())for(const auto& c:o->GetComponents())
		if(auto* collider=dynamic_cast<ColliderComponent*>(c.get());collider&&(collider->HasStaticBody()||collider->HasDynamicBody()))++bodies;
	for(const auto& sensor:impl->sensors)if(impl->state->touching.contains(sensor.item.id)&&!sensor.component->HasStaticBody()&&bodies<56)
	{
		sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Overlap);
		if(sensor.component->SyncStaticBody())++bodies;
		else { sensor.component->SetResponseToChannel(CollisionChannel::Pawn,CollisionResponse::Ignore);sensor.component->UnregisterStaticBody(); }
	}
}
bool InteractionOverlaps::Contains(const std::string& id) const { return impl->state->touching.contains(id); }

