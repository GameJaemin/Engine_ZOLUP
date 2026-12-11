#include "ContentAuthoringTests.h"
#include "InteractionOverlaps.h"
#include "Component/CameraComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/EulerAngles.h"
#include "Renderer/DebugDrawList.h"
#include <functional>

void ContentAuthoringTests::CheckInteractionHighlight(BabyDollApplication& a)
{
	World& w=*a.world;
	// A placed prefab: function object (binding root) with one replaceable art mesh child.
	Transform placed;placed.position={40000,0,0};
	GameObject* root=w.CreateGameObject("Highlight test function",placed);
	GameObject* art=w.CreateGameObject("Art highlight test (replaceable)",Transform{});
	art->SetParent(root);
	const auto* mesh=static_cast<StaticMeshComponent*>(art->AddComponent(std::make_unique<StaticMeshComponent>()));
	const ObjectID rootID=root->GetObjectID();

	InteractionHighlight module;
	DebugDrawList draws;
	Check(module.AppendTo(w,draws)==0,"highlight: no request adds no outline");
	module.Show("test",rootID,InteractionHighlightStyle::Active);
	Check(module.AppendTo(w,draws)==1&&draws.meshOutlines[0].component==mesh,"highlight: request outlines the art mesh under the function object");
	module.Show("other",ObjectID::Generate(),InteractionHighlightStyle::Preview);
	draws={};
	Check(module.AppendTo(w,draws)==1,"highlight: a request for a missing object is skipped");
	module.Show("test",ObjectID{},InteractionHighlightStyle::Active);
	Check(module.Find("test")==nullptr,"highlight: an invalid root hides that owner");

	auto gameplay=std::move(a.contentScene->gameplay);
	auto sensors=std::move(a.interactionOverlaps);
	auto tables=std::move(a.tables);
	auto links=std::move(a.traversal->links);
	auto space=a.space;
	auto latch=a.interactionLatch;
	auto prompt=a.promptActiveTarget;
	auto position=a.player->GetPosition();
	auto* transform=a.camera->GetGameObject()->GetComponent<TransformComponent>();
	auto camera=transform->GetTransform();
	auto gate=a.doorEnabled;
	struct Restore { std::function<void()> run; ~Restore(){run();} } restore{[&]{
		a.contentScene->gameplay=std::move(gameplay);a.interactionOverlaps=std::move(sensors);
		a.tables=std::move(tables);a.traversal->links=std::move(links);a.space=std::move(space);
		a.interactionLatch=latch;a.promptActiveTarget=prompt;a.player->Teleport(position);transform->SetTransform(camera);a.doorEnabled=gate;
		a.interactionHighlight.Hide(BabyDollApplication::InteractionPromptHighlightOwner);
		w.DestroyGameObject(root);
	}};
	a.space={};a.doorEnabled=false;a.interactionLatch={};
	ContentGameplayBinding key;key.item.id="highlight.key";key.item.behavior=ContentBehavior::Key;
	key.item.transform=placed;key.item.interactionBoxHalf={100,120,100};key.root=rootID;
	a.contentScene->gameplay={key};
	const auto look=[&](Vector3 playerAt)
	{
		a.player->Teleport(playerAt);
		Transform view;view.position=playerAt+Vector3{0,100,-200};
		view.rotation=Quaternion::CreateFromEulerAngles({0,0,0});transform->SetTransform(view);
		a.UpdateInteractionPrompt();
		return a.interactionHighlight.Find(BabyDollApplication::InteractionPromptHighlightOwner);
	};
	const InteractionHighlightTarget* target=look({40000,0,-50});
	Check(target&&target->root==rootID&&target->style==InteractionHighlightStyle::Active,
		"highlight: the usable prompt target is outlined as active");
	target=look({40000,0,-250});
	// UI 기획서 v2 14장: 손이 닿지 않는 대상은 작은 흰 점만 띄우고 테두리는 그리지 않는다.
	Check(target==nullptr,
		"highlight: a preview target (outside its box, inside show radius) shows only the white dot, no outline");
	Check(look({40000,0,-1000})==nullptr,"highlight: no prompt beyond the show radius means no outline");
}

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
	first.item.transform.position={0,0,100};first.item.interactionBoxHalf={300,150,300};
	a.contentScene->gameplay={first};a.interactionLatch={};
	TraversalLink passage;passage.kind=TraversalKind::Crawl;passage.start={0,0,-50};passage.end={0,0,50};passage.width=100;
	a.traversal->links={passage};a.player->Teleport({0,0,-100});
	Transform view;view.position={0,100,-300};view.rotation=Quaternion::CreateFromEulerAngles({0,0,0});transform->SetTransform(view);
	Check(a.traversal->SeparatesInteraction(a.player->GetPosition(),first.item.transform.position,120),
		"crawl-only passage separates a nearby object on the opposite side");
	for(float height:{-1.f,80.f,200.f})
		Check(a.traversal->SeparatesInteraction({0,0,-100},{0,height,100},120),
			"far-side shelf height and slightly sunken pickup never bypass the crawl barrier");
	Check(a.traversal->SeparatesInteraction({0,0,-100},{250,0,100},120),
		"standing at a crawl mouth also excludes diagonally placed far-side objects");
	Check(a.SelectV4Interaction().kind!=BabyDollApplication::InteractionKind::Authored,
		"object beyond crawl passage cannot compete with the passage prompt");
	a.contentScene->gameplay[0].item.interactionBoxHalf={20,150,20};
	Check(a.SelectV4Interaction(400).kind!=BabyDollApplication::InteractionKind::Authored,
		"grey preview also excludes objects beyond a crawl passage");
	a.contentScene->gameplay[0].item.interactionBoxHalf={300,150,300};
	a.player->Teleport({0,0,100});a.contentScene->gameplay[0].item.transform.position={0,0,-100};
	Check(a.SelectV4Interaction().kind!=BabyDollApplication::InteractionKind::Authored,
		"opposite-side object is excluded from either end of the passage");
	a.player->Teleport({0,0,200});
	a.contentScene->gameplay[0].item.transform.position={0,0,230};
	Check(a.SelectV4Interaction().kind==BabyDollApplication::InteractionKind::Authored,
		"after crossing the passage the object becomes usable normally");
	Check(!a.traversal->SeparatesInteraction({200,0,-100},{200,0,100},120),
		"an unrelated passage beside the reach line does not suppress interaction");
}

