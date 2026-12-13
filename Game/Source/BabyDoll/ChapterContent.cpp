#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "CardReaderComponent.h"
#include "InteractionOverlaps.h"
#include "ScenarioOverlapTriggers.h"
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "PlayerMoveComponent.h"
#include "StitchBrainComponent.h"
#include "OrbitCameraComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "VoxelDollComponent.h"
#include "PoseAnimatorComponent.h"
#include "Core/Log.h"
#include <algorithm>

void BabyDollApplication::TeleportForTest(const Vector3& position)
{
	audio.Reset();
	traversal->Reset(config.hangDuration); player->Reset(position); previousPlayerPosition=position; previousPlayerYaw=0.0f;
	if (doll) { doll->Reset(position); }
	playerActionRemaining = 0; doorCooldownRemaining = 0; doorCooldownIndex = -1;
	orbit->Reset(position+Vector3{0.0f,config.cameraAimHeight,0.0f},0.0f,config);
	inspect=paused=false; SetCaptured(true);
	// Interaction reach is engine triggers switched on near the player; their
	// overlap events arrive with physics steps, as after any teleport in play.
	for (int step = 0; step < 2 && interactionOverlaps; ++step)
	{
		if (scenarioOverlaps) { scenarioOverlaps->MovePlayer(position); }
		interactionOverlaps->Synchronize(position);
		(void)world->GetPhysicsScene().Update(1.0f / 60.0f);
	}
}

BabyDollApplication::InteractionTarget BabyDollApplication::SelectInteractionPreview() const
{
	if (!levelScenario) { return {}; }
	return SelectInteraction(levelScenario->Tune("interactShowRadius", 400.0f));
}

std::string BabyDollApplication::LockedCardLabel() const
{
	// UI 기획서 v2 20장: 카드가 없으면 키 표시 없이 회색 "Lv.01 카드키 필요".
	// 1층 카드키만 Lv.01로 정해졌다. B1F 레벨 체계는 미정이라 숫자를 붙이지 않는다.
	return levelScenario && levelScenario->chapter == 1 ? "Lv.01 카드키 필요" : "카드키 필요";
}

std::string BabyDollApplication::InteractionActionLabel(const InteractionTarget& target, bool& locked) const
{
	// UI 기획서 v2 14장. 키가 보이는 문구 = 지금 누르면 동작한다. locked = 눌러도 동작하지 않으니 키 없이 회색 사유.
	// 빈 문구 + locked = 플레이어가 쓸 일이 없는 대상(이야기로만 부서지는 바리케이드, 이미 끝난 장치)이라 안내를 띄우지 않는다.
	// 조건은 UseScenarioInteraction의 실제 동작과 같게 둔다. 문구표는 Docs/UIUX_v2_적용설계.md 7장.
	locked = false;
	switch (target.kind)
	{
	case InteractionKind::Table: return "숨기";
	case InteractionKind::Traversal: return "통로 들어가기";
	case InteractionKind::BrassKey: case InteractionKind::SilverKey: return "들기";
	case InteractionKind::Gate: return exitDoor && exitDoor->state.targetOpen ? "문 닫기" : "문 열기";
	case InteractionKind::Authored: break;
	default: return {};
	}
	if (!contentScene || target.index < 0 || target.index >= static_cast<int>(contentScene->gameplay.size())) { return {}; }
	const auto& b = contentScene->gameplay[target.index];
	const auto& item = b.item;
	const std::string& role = item.role;
	const auto* s = levelScenario.get();
	const auto flag = [s](const char* name) { return s && s->Flag(name); };
	const auto deny = [&locked](std::string reason) { locked = true; return reason; };
	const auto hide = [&locked]() { locked = true; return std::string(); };
	const auto insideStaffRoom = [&]()
	{
		const ContentItem* room = s ? s->Find("staff.room") : nullptr;
		return room && ScenarioContains(*room, player->GetPosition());
	};
	if (b.door)
	{
		// 가구 바리케이드는 문 키트로 배치됐지만 플레이어가 여는 문이 아니다. 스티치가 이야기에서 부순다(TRG01_08).
		if (item.designID == "barricade") { return hide(); }
		if (b.door->state.broken) { return hide(); }
		if (b.door->state.targetOpen) { return "문 닫기"; }
		if (s && !item.unlockCondition.empty() && !s->Flag("unlocked:" + item.designID) && !ScenarioCondition(item.unlockCondition))
			return deny("잠겨 있다");
		if (role == "staffDoor" && !flag("staff.opened")) { return deny("안쪽에서 열어야 한다"); }
		if (!b.door->state.locked) { return "문 열기"; }
		const bool permitted = (role == "stairsDoor" && (flag("card1") || flag("stairs.unlocked")))
			|| (role == "cargo" && flag("card2") && flag("elevator.power") && flag("belt.up"))
			|| inventory->Contains(b.door->keyID);
		const bool keycard = b.door->kind == DoorKind::Keycard || role == "stairsDoor" || role == "cargo";
		if (permitted) { return keycard ? "카드키 사용" : "문 열기"; }
		return deny(keycard ? LockedCardLabel() : "잠겨 있다");
	}
	if (s)
	{
		if (role == "staffLever")
		{
			if (!insideStaffRoom()) { return deny("안쪽에서 열어야 한다"); }
			if (flag("card1") || flag("stairs.unlocked")) { return "카드키 사용"; }
			return deny(LockedCardLabel());
		}
		if (role == "cargo")
		{
			if (flag("cargo.started")) { return hide(); }
			if (!flag("card2")) { return deny(LockedCardLabel()); }
			if (!flag("elevator.power") || !flag("belt.up")) { return deny("전원이 필요하다"); }
			return "카드키 사용";
		}
		if (role == "card1" || role == "card2") { return "들기"; }
		if (role == "doorReader")
		{
			// 이 리더기로만 열리는 문(openedBy)이 열려 있으면 더 할 일이 없다.
			const auto door = std::find_if(contentScene->gameplay.begin(), contentScene->gameplay.end(),
				[&](const ContentGameplayBinding& o) { return o.door && !o.destroyed && o.item.openedBy == item.designID; });
			if (door == contentScene->gameplay.end() || door->door->state.targetOpen || door->door->state.broken) { return hide(); }
			if (ScenarioCondition(item.activationCondition)) { return "카드키 사용"; }
			return deny(flag("card1") ? "전원이 필요하다" : LockedCardLabel());
		}
		if (role == "slot")
		{
			// completionFlag 가 있는 연결부는 배치된 장치다(B1F 상층 배터리 연결부). keyID 부품을 받는다.
			const bool placed = !item.completionFlag.empty();
			if (flag(placed ? item.completionFlag.c_str() : "power")) { return hide(); }
			if (!inventory->Contains(placed ? item.keyID : 102)) { return deny(placed ? "배터리 커넥터 필요" : "연결 부품 필요"); }
			return "연결하기";
		}
		if (role == "pamphlet" || role == "map") { return "지도 보기"; }
		if (role == "sign") { return "읽기"; }
		if (role == "secpanel") { return "제어판 열기"; }
		if (item.reusableDevice && (role == "generator" || role == "convpanel"))
		{
			if (!item.completionFlag.empty() && s->Flag(item.completionFlag)) { return hide(); }
			if (!ScenarioCondition(item.activationCondition)) { return deny("아직 쓸 수 없다"); }
			return role == "generator" ? "발전기 열기" : "제어판 열기";
		}
		if (role == "generator")
		{
			if (flag("elevator.power")) { return hide(); }
			if (!flag("power")) { return deny("전선을 먼저 연결해야 한다"); }
			return "발전기 열기";
		}
		if (role == "convpanel")
		{
			if (flag("belt.up")) { return hide(); }
			if (!flag("power") || !flag("card2") || !flag("elevator.power")) { return deny("아직 쓸 수 없다"); }
			return "제어판 열기";
		}
		if (role == "beltDown" || role == "beltUp" || role == "conveyor")
		{
			if (s->ride > 0) { return hide(); }
			if (role == "beltDown" && flag("belt.up")) { return hide(); }
			if (role == "beltUp" && (!flag("belt.up") || !flag("card2") || !flag("elevator.power"))) { return deny("아직 쓸 수 없다"); }
			if (role == "conveyor" && !ScenarioCondition(item.activationCondition)) { return deny("아직 쓸 수 없다"); }
			return "벨트 타기";
		}
	}
	switch (item.behavior)
	{
	case ContentBehavior::Key: case ContentBehavior::Lure:
		return inventory->Get(1) > 0 && item.behavior == ContentBehavior::Lure ? "바꿔 들기" : "들기";
	case ContentBehavior::EvacuationMap: return "지도 보기";
	default: return "작동";
	}
}

/** 숨기처럼 키를 누르고 있어야 하는 대상인가. 안내를 Hold 모양(원형 테두리 + "누르고 있기")으로 그린다. */
bool BabyDollApplication::InteractionNeedsHold(const InteractionTarget& target) const
{
	return target.kind == InteractionKind::Table;
}

void BabyDollApplication::UseHand(int hand)
{
	if (hand != 1) { return; }
	if(playerActionLockRemaining>0)return;
	const auto target = SelectInteraction();
	const bool keepCarry = inventory->Get(1) > 0 && target.kind == InteractionKind::Authored &&
		contentScene && target.index >= 0 && target.index < static_cast<int>(contentScene->gameplay.size()) &&
		(contentScene->gameplay[target.index].door || contentScene->gameplay[target.index].item.behavior == ContentBehavior::Mechanism);
	// 방금 쓴 문을 연타하면 대기 시간이 끝날 때까지 문도, 상호작용 동작도 받지 않는다.
	if (!traversal->IsActive() && player->GetMode() == PlayerMode::Moving)
	{
		const auto pressed = target;
		if (pressed.kind == InteractionKind::Authored && contentScene && pressed.index >= 0
			&& pressed.index < static_cast<int>(contentScene->gameplay.size()))
		{
			// v5 4.0·7.3: while a door is still opening or closing, or within
			// doorUseCooldown (Interact_Door 1.2 s) of the last use, T on it does
			// nothing (no second animation either). The lock follows the rule
			// value, not the imported clip length.
			const auto* door = contentScene->gameplay[pressed.index].door;
			const bool moving = door && std::abs((door->state.targetOpen ? 1.0f : 0.0f) - door->state.opening) > 0.001f;
			const bool sameDoorBusy = pressed.index == doorCooldownIndex && doorCooldownRemaining > 0.0f;
			if (moving || (door && sameDoorBusy)) { return; }
			bool locked=false;
			const auto reason=InteractionActionLabel(pressed,locked);
			if(locked) {
				// 빈 사유 = 안내를 띄우지 않는 대상(바리케이드, 끝난 장치). 눌러도 조용히 아무 일도 없다.
				if(reason.empty())return;
				CardReaderComponent::Notify(contentScene->gameplay[pressed.index].item.designID,false);
				if(lockedFeedback){lockedFeedbackStart=gameTime;toast=reason;toastTime=2;audio.Play("ui_tick",player->GetPosition(),.25f);}
				return;
			}
		}
	}
	if (!keepCarry)
	{
		if (doll) { doll->UseHand(hand); }
		playerActionRemaining = 0.45f;
		playerActionKind=inventory->Get(1)>0&&playerCharacter.clips.contains("interactCarry")&&playerAnimator&&playerAnimator->GetClipDuration(playerCharacter.Clip("interactCarry"))>0?"interactCarry":"interact";
		playerActionRestart = true;
		player->ResetFootOrder(); // 상호작용 동작이 들어가면 이동키 순서를 처음부터 다시 받는다.
		if (playerAnimator && playerCharacter.clips.contains(std::string(playerActionKind)))
			playerActionRemaining = (std::max)(0.45f, playerAnimator->GetClipDuration(playerCharacter.Clip(playerActionKind)));
	}
	if (traversal->IsActive())
	{
		if(traversal->GetLink()->kind==TraversalKind::Ladder)
		{
			if(!traversal->Leave(*player,space,config)&&traversal->GetLink()->kind==TraversalKind::Crawl) {toast="출구까지 기어간 뒤 일어나자"; toastTime=2.0f;}
		}
		return;
	}
	if (player->GetMode() == PlayerMode::Hidden) { return; }
	if (player->GetMode() != PlayerMode::Moving) { return; }
	if (target.kind == InteractionKind::Traversal) {
		if(!traversal->Begin(target.index, *player, config, &space)){toast="통로 입구에 더 가까이 다가가자";toastTime=2;Log::Write(LogLevel::Warning,"BabyDoll","Selected passage entry is blocked");return;}
		// v5 4.0·4.4: T enters the passage; the crawl to the far end is automatic
		// (TraversalComponent). passageUsed is raised when the crawl finishes.
		return;
	}
	if (target.kind == InteractionKind::Authored)
	{
		if (contentScene && target.index >= 0 && target.index < static_cast<int>(contentScene->gameplay.size()) && contentScene->gameplay[target.index].door)
		{
			doorCooldownIndex = target.index;
			doorCooldownRemaining = config.doorUseCooldown;
		}
		const auto heldBefore=inventory->Capture();
		const bool used=UseContentGameplay(hand, target.index);
		if(used&&inventory->Capture()!=heldBefore&&(contentScene->gameplay[target.index].item.behavior==ContentBehavior::Key||contentScene->gameplay[target.index].item.behavior==ContentBehavior::Lure)){
			playerActionKind="pickup";playerActionRemaining=playerActionLockRemaining=levelScenario?levelScenario->Tune("pickupSeconds",1.2f):1.2f;playerActionRestart=true;player->ResetFootOrder();
		}
		return;
	}
	if (target.kind == InteractionKind::SilverKey)
	{
		if (inventory->Take(2,hand)) { ApplyProgressVisuals(); }
		return;
	}
	if (target.kind == InteractionKind::BrassKey)
	{
		if (inventory->Take(1,hand) && progress.TakeKey()) { ApplyProgressVisuals(); }
		return;
	}
	if (target.kind == InteractionKind::Gate)
	{
		const bool wasLocked = exitDoor->state.locked;
		if (exitDoor->Use(inventory->Get(hand)))
		{
			if (wasLocked && exitDoor->keyID > 0) { inventory->Consume(); }
			if (progress.HasKey()) { progress.stage = exitDoor->state.targetOpen ? EscapeStage::ReachExit : EscapeStage::ReturnToExit; }
			objectSounds->Trigger("exit","door",exitDoor->state.targetOpen ? "Open" : "Close",layout.doorPosition);
		}
		else { toast = "맞는 카드키가 필요하다"; toastTime = 2.0f; }
		return;
	}
	if (target.kind == InteractionKind::Table) { Interact(target.index); return; }
	if (levelScenario) { if(DropScenarioItem()&&playerAnimator&&playerCharacter.clips.contains("putDown")&&playerAnimator->GetClipDuration(playerCharacter.Clip("putDown"))>0){playerActionKind="putDown";playerActionRemaining=playerAnimator->GetClipDuration(playerCharacter.Clip("putDown"));playerActionLockRemaining=playerActionRemaining;player->ResetFootOrder();} return; }
	if (!ReleaseLure() && inventory->Contains(2))
	{
		inventory->Consume();
		ApplyProgressVisuals();
		toast = "카드키를 원래 자리에 돌려놓았다";
		toastTime = 2;
	}
}
