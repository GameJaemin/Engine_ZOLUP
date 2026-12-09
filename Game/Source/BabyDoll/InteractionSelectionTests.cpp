#include "ContentAuthoringTests.h"
#include "InteractionOverlaps.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/EulerAngles.h"
#include <functional>

void ContentAuthoringTests::CheckInteractionBoxes(BabyDollApplication& a)
{
	auto gameplay=std::move(a.contentScene->gameplay);
	auto sensors=std::move(a.interactionOverlaps);
	auto tables=std::move(a.tables);
	auto links=std::move(a.traversal->links);
	auto space=a.space;
	auto latch=a.interactionLatch;
	auto position=a.player->GetPosition();
	auto* transform=a.camera->GetGameObject()->GetComponent<TransformComponent>();
	auto camera=transform->GetTransform();
	auto gate=a.doorEnabled;
	struct Restore { std::function<void()> run; ~Restore(){run();} } restore{[&]{
		a.contentScene->gameplay=std::move(gameplay);a.interactionOverlaps=std::move(sensors);
		a.tables=std::move(tables);a.traversal->links=std::move(links);a.space=std::move(space);
		a.interactionLatch=latch;a.player->Teleport(position);transform->SetTransform(camera);a.doorEnabled=gate;
	}};
	a.space={};a.doorEnabled=false;a.interactionLatch={};
	ContentGameplayBinding first;first.item.id="selection.first";first.item.behavior=ContentBehavior::Key;
	first.item.transform.position={40000,0,0};first.item.interactionBoxHalf={100,120,100};
	a.contentScene->gameplay={first};
	for(float x:{-90.f,0.f,90.f})for(float z:{-90.f,0.f,90.f})for(float yaw:{0.f,90.f,180.f,270.f})
	{
		a.player->Teleport(first.item.transform.position+Vector3{x,0,z});
		Transform view;view.position=a.player->GetPosition()+Vector3{0,100,-200};
		view.rotation=Quaternion::CreateFromEulerAngles({0,yaw,0});transform->SetTransform(view);
		const auto selected=a.SelectV4Interaction();
		Check(selected.kind==BabyDollApplication::InteractionKind::Authored&&selected.index==0,
			"inside authored interaction box works at multiple points and every view yaw");
	}
	a.player->Teleport({40200,0,0});
	Check(a.SelectV4Interaction().kind==BabyDollApplication::InteractionKind::None,"outside box never activates target");
	auto second=first;second.item.id="selection.second";second.item.transform.position.x+=1;
	a.contentScene->gameplay.push_back(second);a.player->Teleport({40000,0,-50});
	int retained=-1;
	for(int n=0;n<30;++n)
	{
		Transform view;view.position={40000,100,-250};view.rotation=Quaternion::CreateFromEulerAngles({0,(n%2? .1f:-.1f),0});
		transform->SetTransform(view);auto selected=a.SelectV4Interaction();
		if(n==0)retained=selected.index;
		Check(selected.kind==BabyDollApplication::InteractionKind::Authored&&selected.index==retained,
			"overlapping boxes keep one target across tiny view changes");
	}
	a.player->Teleport({40100.5f,0,0});
	auto selected=a.SelectV4Interaction();
	Check(selected.kind==BabyDollApplication::InteractionKind::Authored&&selected.index==1,
		"leaving latched box immediately releases it for remaining candidate");
}

