#pragma once

#include "CameraCeiling.h"
#include "GameplaySpace.h"
#include "HideTableComponent.h"
#include "InteractionHighlight.h"
#include "InteractionPromptUi.h"
#include "WidgetLogic/Hud/CinematicHide.h"
#include "WidgetLogic/Hud/FootTurnView.h"
#include "WidgetLogic/Hud/RearCamView.h"
#include "WidgetLogic/Hud/TutorialGuide.h"
#include "WidgetLogic/Hud/TutorialView.h"
#include "WidgetLogic/Map/MapPlan.h"
#include "WidgetLogic/Map/MapView.h"
#include "WidgetLogic/Map/ReadImageView.h"
#include "WidgetLogic/Menu/MenuScreens.h"
#include "WidgetLogic/Minigame/MinigameScreens.h"
#include "PrototypeInputAdapter.h"
#include "PhysicsProps.h"
#include "EscapeScenario.h"
#include "DoorComponent.h"
#include "StitchBrainComponent.h"
#include "StitchCreatureAnimation.h"
#include "HeartComponent.h"
#include "BabyDollAudio.h"
#include "CharacterContent.h"
#include "ContextWorld.h"
#include "LevelScenario.h"
#include "ProximityLightComponent.h"

#include "Input/InputState.h"
#include "ObjectID.h"

#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <string>

class World;
class GameObject;
class CameraComponent;
class TransformComponent;
class PlayerMoveComponent;
class HeartComponent;
class HearingComponent;
class StitchBrainComponent;
class OrbitCameraComponent;
class PoseAnimatorComponent;
class SequencePlayerComponent;
class RearCameraComponent;
class ProximityLightComponent;
struct ImDrawList;
struct ImVec2;
class CaughtCameraComponent;
class PointLightComponent;
class SpotLightComponent;
class Model;
class Material;
class StaticMesh;
class VoxelDollComponent;
class TraversalComponent;
class HandInventoryComponent;
class ObjectSoundComponent;
class StitchVisualComponent;
class CheckpointWriter;
class ScenarioOverlapTriggers;
class InteractionOverlaps;
struct PlayerUi;
struct ContentSceneState;
struct ContentGameplayBinding;
struct BabyDollOnline;
struct BabyDollOnlineLaunch;
struct OnlineTick;
struct OnlineEvent;
namespace ScenarioPresentation { struct Goal; }

struct LureTuning;
class LurePathPreview;
class ObjectSoundRings;
struct ScenarioStitchActors;

// 겉모습 Art 프리팹의 메시 객체 하나와, 만들 때 그 객체에 덮어써 있던 재질 목록(슬롯 순서, 덮어쓰지 않은 슬롯은 비어 있음).
struct ArtMaterialRecord
{
	ObjectID object;
	std::vector<std::shared_ptr<const Material>> materials;
};

struct ContentGameplaySnapshot
{
				std::string id;
				bool acquired=false;
	bool destroyed = false;
	Vector3 worldPosition;
				DoorState door;
				HideTableSnapshot hiding;
	Vector3 lurePosition;
	Vector3 lureDirection;
	float lureRemaining = 0.0f;
	bool lurePlaced = false;
};
struct PrototypeCheckpoint
{
	Vector3 playerPosition;
	Vector3 monsterPosition;
	std::vector<HideTableSnapshot> tables = std::vector<HideTableSnapshot>(2);
	bool valid = false;
	EscapeProgress progress;
	std::array<int, 2> hands{};
	DoorState door;
	int playerLastFoot = -1;
	StitchSnapshot monster;
	std::vector<Transform> props;
	HeartComponent::Snapshot heart;
	std::uint64_t soundSequence = 0;
	std::string contentRevision;
	std::string checkpointID;
	// 세이브 포인트 이름(장 번호와 목표 문구). 개발자 도구 목록에만 쓴다.
	std::string label;
	std::string scenarioState;
	float facingYaw = 0.0f;
	std::vector<ContentGameplaySnapshot> gameplay;
};

/** 조립과 실행 순서만 담당한다. 컴포넌트는 World 소유이며 이 앱이 World보다 먼저 참조를 비운다. */
class BabyDollApplication final
{
	friend class PrototypeMapComponent;
public:
	// 게임 규칙의 고정 시뮬레이션 간격이다. 온라인 두 PC도 이 틱 단위로 맞춘다.
	static constexpr float SimulationStep = 1.0f / 120.0f;
	BabyDollApplication();
	~BabyDollApplication();
	/** world를 빌린 뒤 한 번 부른다. 실패하면 Shutdown으로 정리한다. */
	bool Initialize();
	/** 실행기 Tick에서 World의 이번 프레임 입력으로 부른다. */
	void Update(const InputState& input, float deltaTime);
	/** 시나리오 HUD 위젯을 이번 프레임 상태로 갱신한다. Update 뒤에 부른다. */
	void UpdateScenarioWidgets();
	/** 추격과 붙잡힘 화면 효과(채도, 후처리)를 세션 카메라에 넣는다. Update 뒤에 부른다. */
	void ApplyCameraEffects();
	/** Tab 개발자 도구(소리 값, 개발자 도구 창)를 ImGui로 그린다. 앱 OnGui 시간에만 부른다. */
	void DrawDeveloperGui();
	/** Tab: 개발자 도구를 켜고 끈다. 켤 때 잡힌 커서를 풀어 버튼을 누를 수 있게 하고, 끌 때 켜기 전에 잡혀 있었으면 다시 잡는다. */
	void ToggleDeveloperTools();
	/** 플레이어를 spot의 위치와 방향에 놓고 카메라를 그 뒤로 맞춘다. 진행 상태는 바꾸지 않는다. */
	void PlacePlayerAt(const ContentItem& spot);
	/** 개발자 도구: 대본 상태(장, 단계, 실행 중 줄, 플래그, 발동한 트리거)를 그린다. 플래그는 눌러서 켜고 끄는 요청을 넣는다. */
	void DrawScenarioState();
	/** 게임 화면에서 클릭하면 마우스를 잡아도 되는 상태면 true다. 메뉴, 읽기 화면, 일시정지 중에는 false다. */
	bool CanCaptureOnClick() const;
	void Shutdown() noexcept;
	/** 명령줄로 받은 온라인 시작 설정이다. Initialize 뒤, 첫 Update 전에 호출한다. */
	void ConfigureOnlineLaunch(const BabyDollOnlineLaunch& launch);
	// Starts a level change (LevelTransitionComponent, or a "level" trigger step).
	// Ignored while one is already running.
	void BeginLevelTransition(const std::string& level, const std::string& arrival, float seconds);
	// Same fade, but the player moves inside this map (Level_Main: 1F stairs ->
	// B1F, FloorTransitionComponent): at full black the chapter changes and the
	// player arrives at arrival (designID, empty: the chapter's start).
	void BeginFloorTransition(const std::string& arrival, int chapter, float seconds);
	// Asks the Engine to open level (project-relative) next frame in place of
	// this map; the new map's runner arrives at arrival (designID, empty: its
	// start). Only the first request counts.
	void RequestLevel(const std::string& level, const std::string& arrival);
	/** RequestLevel의 arrival 자리에 넣으면 그 레벨을 이어서 하지 않고 타이틀 화면으로 연다. */
	static constexpr const char* OpenAtTitle = "@title";

private:
	bool HandleWidgetMenu(const InputState& input, float elapsed);
	void UpdateWidgetMenus(const InputState& input, float elapsed);
	// 메뉴 화면(WidgetLogic/Menu)을 띄운다. rows는 시작·Esc·클리어 메뉴 줄이다.
	// elapsed(초)는 시작 메뉴와 클리어 화면의 이름 띠를 흘린다.
	void UpdateMenuScreens(const InputState& input, bool menu, float fade, const std::vector<std::string>& rows, float elapsed);
	void UpdateWidgetHud(float elapsed);
	// 발 차례 버튼(WidgetLogic/Hud)을 HUD 페이드 fade로 맞춘다. shown이 false면 숨긴다.
	void UpdateFootTurnScreen(float elapsed, float fade, bool shown);
	// 초반 조작 안내(WidgetLogic/Hud/TutorialView). Start를 부르면 맵 수치 tutorialDelay 뒤에 뜨고 걸음 수에 따라 사라진다.
	void StartTutorialGuide();
	void UpdateTutorialScreen(float elapsed, float fade, bool shown);
	// 후방 CCTV(WidgetLogic/Hud/RearCamView)를 HUD 페이드 fade로 맞춘다.
	void UpdateRearCamScreen(float fade);
	// HUD 위젯을 새로 붙인 뒤, 원래 그 위에 있던 층(맵 이동 어둡게 칸, 상호작용 안내)을 다시 올린다.
	void RaiseLayersOverHud();
	// 연출 중 HUD 숨김(WidgetLogic/Hud/CinematicHide)을 갱신하고 HUD에 곱할 값(0~1)을 돌려준다.
	// HUD를 고치거나 새로 더하면 기존 숨김 값에 이 값(cinematicHide.Alpha() / Hiding())을 함께 건다.
	float UpdateCinematicHide(float elapsed);
	void UpdateWidgetModals(const InputState& input, float elapsed);
	// 발전기, 컨베이어 제어판 화면(WidgetLogic/Minigame)을 띄운다.
	void UpdateMinigameScreens(const InputState& input, float elapsed);
	// 지도 화면(WidgetLogic/Map, 안내판·팸플릿)을 띄운다. 새 화면으로 그렸으면 true다.
	bool UpdateMapScreen(const InputState& input);
	// 그림 경로(.png)가 적힌 안내문을 열면 그림 화면을 띄운다. 띄웠으면 true.
	bool UpdateReadImageScreen();
	// Level change fade (LevelFadeAlpha) as widgets over the other HUD roots.
	void UpdateWidgetLevelFade(float elapsed);
	// 함정(파쇄기) 사망 화면 길이. 룰 튜닝 hazardDeathSeconds.
	float HazardDeathSeconds() const;
	void BeginWidgetRun(bool load);
	// 맵을 연 뒤 아직 한 번도 시작하지 않았다(타이틀 화면 그대로). 이때 게임 시작은 맵을 다시 열지 않고
	// 다시 초기화하지도 않는다: 연 직후 상태가 곧 새 게임 상태라, 다시 열면 화면이 1~2초 멈춘다.
	bool runUntouched = false;
	std::unique_ptr<PlayerUi> playerUi;
	World* GetWidgetWorld() const { return world.get(); }
	// 온라인 협동(LAN). BabyDollOnline.cpp에 구현한다. online이 없으면 기존 로컬 플레이 그대로다.
	void ApplyConfiguredOnlineLaunch();
	void SendOnlineState();
	std::vector<std::uint8_t> CaptureScenarioOnline() const;
	bool ApplyScenarioOnline(const std::vector<std::uint8_t>& bytes, std::uint64_t hash);
	void PlayReplicatedCue(const std::string& cue, const Vector3& position, float volume = 1, const std::string& wav = {});
	bool OnlineActive() const;
	bool OnlineGuest() const;
	bool OnlineAutoTest() const;
	bool OnlineAudioLive() const;
	bool OpenOnline(bool host);
	void LeaveOnline();
	void UpdateOnline(const PrototypeInputFrame& frame, float elapsed);
	void UpdateOnlineHost(const PrototypeInputFrame& frame, float elapsed);
	void UpdateOnlineGuest(const PrototypeInputFrame& frame, float elapsed);
	void HandleOnlineMessage(const std::vector<std::uint8_t>& message);
	void ApplyOnlineEvent(const OnlineEvent& event);
	void RunOnlineTick(const OnlineTick& tick);
	void StartOnlineRun();
	void SetOnlineCaptured(bool value);
	void FinishOnlineAutoTest(const char* reason);
	std::unique_ptr<BabyDollOnline> online;
	std::unique_ptr<BabyDollOnlineLaunch> onlineLaunch;
	bool onlineMode = false;
	GameObject* RigBox(const std::string& name, const Vector3& center, const Vector3& size, const std::string& materialPath, GameObject* parent);
	void CollectAuthoredSounds();
	bool HasAuthoredLoop(std::string_view cue) const;
	void UpdateAuthoredSoundLoops(bool live);
	struct SoundLoop { ObjectID row, owner; };
	std::vector<SoundLoop> soundLoops;
	GameObject* Box(const std::string& name, const Vector3& center, const Vector3& size, const Vector3& color, GameObject* parent = nullptr, bool collides = true);
	bool BuildMonster(std::string_view role = "stitch");
	bool InitializeScenarioStitches();
	void SelectScenarioStitch(int chapter);
	void FilterScenarioPatrol();
	void CloseStairShutter();
	void EnterBasementChapter();
	// B1F patrol route and speeds (EnterBasementChapter, and a chapter 2 checkpoint restore).
	void ApplyBasementPatrol();
	// patrol|<spec>: a placed PatrolRoute ID or a comma list of point IDs. Remembers spec in the scenario state for checkpoints.
	void ApplyScenarioPatrolRoute(const std::string& spec);
	// cm from Stitch to the edge of a door's box (QA 1F-05: a wide barrier or a door hinged at one end is reached long before its pivot).
	float StitchDoorGap(const ContentGameplayBinding& binding) const;
	void FinishFloorTransition();
	std::unique_ptr<ScenarioStitchActors> scenarioStitches;
	bool LoadCharacterContent();
	bool BuildPlayerCharacter();
	/**
	 * parent 아래 partName 부품을 character.artPath의 Art 프리팹 인스턴스로 맞추고(없거나 다른 프리팹이면 새로 만듦) 그 루트를 반환한다.
	 * Art 안에는 모델이 있는 AnimationComponent가 하나 있어야 하며, 모델 객체는 Art 루트 기준 원점, 회전 0, 크기 1이라고 본다(크기 맞추기가 모델 경계를 씀).
	 * Art가 덮어쓴 재질은 records에 더한다. 실패하면 로그를 남기고 nullptr를 반환한다.
	 */
	GameObject* PlaceCharacterArt(GameObject& parent, std::string_view partName, const BabyDollCharacter& character, const std::string& name, std::vector<ArtMaterialRecord>& records);
	void ApplyPlayerStartCharacter(const ContentItem& start);
	void PresentPlayerCharacter(float deltaTime, float speed);
	GameObject* GetPlayerHandAnchor(int hand);
	void UseHand(int hand);
	bool ReleaseLure();
	/** The held lure's timing, distance, speed and noise radius: its own fields, else the map rules. */
	LureTuning ResolveLure(const ContentItem& item) const;
	/** Floor point in front of the player where a held item is put down. */
	Vector3 LureDropSpot() const;
	/** Green path arrow for a held wind-up lure (LureMotion prediction). */
	void PresentLurePath();
	std::unique_ptr<LurePathPreview> lurePathPreview;
	// 유리 밟음·오리·라디오 소리 범위 링(노랑).
	std::unique_ptr<ObjectSoundRings> objectRings;
	// 유리 위를 걸은 거리(걸음마다 소리)와 마지막 위치, 링에 그릴 마지막 반경.
	float glassTravel = 0.0f, glassRingRadius = 0.0f;
	Vector3 glassLastPosition;
	bool wasOnGlass = false;
	void StepGlassWalking(float dt);
	enum class InteractionKind { None, Table, Traversal, Authored, BrassKey, SilverKey, Gate };
	struct InteractionTarget { InteractionKind kind = InteractionKind::None; int index = -1; };
	mutable InteractionTarget interactionLatch;
	bool lockedFeedback = true;
	float lockedFeedbackStart = -100.0f;
	/** previewRange가 0이면 지금 쓸 수 있는 대상을, 양수면 그 반경(cm) 안의 미리보기 대상을 고른다. */
	InteractionTarget SelectInteraction(float previewRange = 0) const;
	/** v5 4.8: 사용 반경 밖, interactShowRadius(400 cm) 안의 대상. 회색 비활성 안내에만 쓴다. */
	InteractionTarget SelectInteractionPreview() const;
	/** v5 4.8 고정 행동 이름(들기, 문 열기, 숨기 …). locked는 눌러도 동작하지 않는 잠긴 대상이다. */
	std::string InteractionActionLabel(const InteractionTarget& target, bool& locked) const;
	/** 카드키가 없어 잠긴 대상의 회색 사유 문구다. */
	std::string LockedCardLabel() const;
	bool InteractionNeedsHold(const InteractionTarget& target) const;
	/** 엔진 위젯 상호작용 안내와 대상 외곽선을 이번 프레임 상태에 맞춘다. Present 뒤에 호출한다. */
	void UpdateInteractionPrompt();
	/** target이 가리키는 맵 배치 오브젝트(프리팹의 "기능" 오브젝트)다. 배치 오브젝트가 없는 대상(이전 규칙의 Gate, 열쇠)이면 nullopt다. */
	std::optional<ObjectID> FindInteractionRoot(const InteractionTarget& target) const;
	/** 상호작용 안내(흰 점·키 안내)를 붙일 대상의 월드 위치다. 대상이 없으면 nullopt다. */
	std::optional<Vector3> InteractionAnchor(const InteractionTarget& target) const;
	void SaveCheckpoint(bool writeDisk = true);
	// path(CheckpointPath() 같은 프로젝트 상대 경로)의 저장을 검사하고 복구한다. 맵이 다르거나 설 수 없으면 false다.
	bool LoadCheckpoint(const std::string& path);
	void SetCaptured(bool captured);
	void ResetRun(bool clearSaved = true);
	void ClearCheckpointFile();
	void RestoreCheckpoint();
	void BeginCaught();
	// Death without Stitch (the belt shredder): same respawn, camera stays on the player.
	void BeginHazardDeath();
	// Down belt (ride 1): the player walks freely on the belt while it pushes him
	// toward the shredder; runs after the player's own step (BeltRide.cpp).
	void StepBeltRide(float deltaTime);
	// Steps off the belt at the arrival marker (b1.landing / b1.top), or at a given spot.
	void FinishBeltRide(bool up, const Vector3* at = nullptr);
	// A pending scenario checkpoint (checkpoint step) saved now, if the player can stand here. Returns whether it saved.
	bool CommitScenarioCheckpoint();
	float BeltExitDistance(const Vector3& a, const Vector3& b) const;
	// Up belt: Stitch has left the belt beside the conveyor door and walks out to b1.top (no Climb clip).
	bool monsterBeltStepping = false;
	void ApplyProgressVisuals();
	int FindObjectiveInteraction() const;
	void Simulate(const PrototypeCommand& command, float deltaTime);
	void Present(float deltaTime);
	void Interact(int selected = -1);
	bool IsOccupiedTableBeingSmashed() const;
	void LeaveTable(bool forced);
	// Where the player comes out of the occupied table: the exit the view (and held
	// move keys) picks, and for a broken table (forced) the roll past it.
	bool TableLeaveDestination(bool forced, Vector3& destination) const;
	/** False means no reachable standing landing remains; recover via checkpoint. */
	bool AdvanceTableExit(float deltaTime);
	void ApplyTableVisuals();
	void DrawPanelContents();
	int FindInteraction() const;

private:
	void InitializeContentScene();
	void RegisterContentObjects(const std::vector<ObjectID>& before);
	bool ApplyContentScene();
	// Registers every ProximityLightComponent in the world (art lights included) and
	// gives each its Room Area for the Room mode.
	void CollectProximityLights();
	void UpdateContentAudio();
	void StopContentAudio();
	void CheckContentCheckpoints();
				void BuildContentGameplay();
				bool UseContentGameplay(int hand, int selected = -1);
	int FindContentGameplayInteraction() const;
				void StepContentGameplay(float dt);
				void ResetContentGameplay();
				std::vector<ContentGameplaySnapshot> CaptureContentGameplay() const;
				void RestoreContentGameplay(const std::vector<ContentGameplaySnapshot>& states);
	bool ValidateContentPlay(std::string& error,bool requirePlayer=true) const;
	std::string CheckpointPath() const;
	// 개발자 도구 세이브 포인트 폴더(맵 지문마다 하나)와 그 안에 지금 checkpoint를 지점 파일로 쓰기, 목록 다시 읽기.
	std::string DevCheckpointFolder() const;
	void SaveDevCheckpoint();
	void RefreshDevCheckpoints();
	/** 저장된 위치와 방향을 적용한다. 이동에 실패하면 개발자 도구에 표시할 이유를 반환한다. */
	const char* MoveToDevCheckpoint(const std::string& path);
	void ApplyPlayerPlacement(const Vector3& position, float yaw);
	ContentSceneState* contentScene = nullptr;
	std::map<std::string,float> nativeRuleOverrides;
	std::unique_ptr<ContentSceneState> nativeScene;
	std::string nativeNetworkIdentity;
	std::vector<ObjectID> authoringRoots;
	std::vector<ObjectID> contentBuildObjects;
	bool collectingContent = false;
	Vector3 playerStart{0.0f,0.0f,-1100.0f};
	Vector3 monsterStart{0.0f,0.0f,850.0f};
	float playerStartYaw = 0.0f;
	// Pose of the placed player character (Player prefab) when the map has no Player Start.
	std::optional<Transform> placedPlayerPose;
	int placedPlayerCount = 0;
	Vector3 silverKeyPosition{1200.0f,640.0f,1200.0f};
	bool brassKeyEnabled=true,silverKeyEnabled=true;
	bool doorEnabled=true,monsterPlaced=true;
	bool exitGoalEnabled=true;
	Transform exitGoalTransform;
	std::vector<bool> deletedTables = std::vector<bool>(2,false);
	std::vector<bool> deletedLamps;
	ContextWorld world;
	PrototypeConfig config;
	bool genericContentMode = false;
	// Story floor maps (PrototypeMapComponent). The combined map keeps both
	// chapters: startChapter 1 and no nextLevel.
	int mapStartChapter = 1;
	std::string mapNextLevel, mapFirstLevel;
	bool CanReopenFirstLevel() const;
	bool arrivalPending = false; // loaded by a floor change: start without the title
	bool levelOpenRequested = false; // RequestLevel ran: the Engine opens that map next frame
	// World::SubscribeOpenLevelFailed; subscribed by Initialize, released by Shutdown.
	std::uint64_t openLevelFailedSubscription = 0;
	std::string arrivalID; // set when this map was loaded by a level step: where to arrive
	// A trigger's "level|map|arrival|seconds" step: the screen fades to black,
	// input stops, then the host loads the map (Kit/Level Transition prefab).
	// inPlace: a floor change inside this map (BeginFloorTransition) instead of a map load.
	struct LevelTransitionState {
		std::string level, arrival; float seconds = 1, elapsed = 0; bool inPlace = false; int chapter = 0;
		bool Active() const { return !level.empty() || inPlace; }
	};
	LevelTransitionState levelTransition;
	float arrivalFade = 0; // fade-in left after arriving from another map
	static constexpr float ArrivalFadeSeconds = .8f;
	float LevelFadeAlpha() const;
	bool MapHasChapter(int chapter) const { return chapter == 2 ? mapStartChapter == 2 || mapNextLevel.empty() : mapStartChapter == 1; }
	// The combined map keeps both floors and shows only the current one (by
	// height). A floor map holds one floor: its stairs below -100 stay visible.
	bool SplitFloorsByHeight() const { return MapHasChapter(1) && MapHasChapter(2); }
	bool InBasement(const Vector3& p) const { return mapStartChapter == 2 || p.y < -900; }
	std::unique_ptr<LevelScenario> levelScenario;
	std::unique_ptr<ScenarioOverlapTriggers> scenarioOverlaps;
	std::unique_ptr<InteractionOverlaps> interactionOverlaps;
 struct ScenarioVisualEntry {
   std::vector<std::pair<ObjectID,std::shared_ptr<const StaticMesh>>> meshes;
   bool visible=true;
   // Its art plays its own break clip (PropAnimation condition broken:<id>), so it stays visible once broken.
   bool keepBroken=false;
 };
 std::map<std::string,ScenarioVisualEntry> scenarioVisualCache;
 /** 표시 갱신이 매 프레임 다시 찾지 않도록 맵을 읽은 뒤 아이템마다 한 번 구해 둔 값이다.
     ApplyContentScene 뒤에 만들고, 콘텐츠를 비울 때 같이 비운다. */
 struct ScenarioVisualItem {
   std::size_t item = 0;                    // contentScene->document.items 번호
   ObjectID root;                           // runtimeRoots[item.id]
   int binding = -1;                        // ScenarioBinding(designID)의 gameplay 번호, 없으면 -1
   ScenarioVisualEntry* visual = nullptr;   // CacheScenarioVisuals가 채운다. 그 전에는 nullptr
   std::string brokenFlag, disabledFlag;    // "broken:" + designID, "disabled:" + designID
   bool alwaysHidden = false;               // trigger, marker, patrol2, room, oneway
   bool logicVolume = false;                // 크기를 바꾸지 않고 메시만 숨기는 논리 상자
   bool hasPointLight = false;              // 루트에 PointLightComponent가 있었는가
 };
 std::vector<ScenarioVisualItem> scenarioVisualItems;
 void BuildScenarioVisualItems();
 bool KeepsBrokenArt(const std::string& designID) const;
 /** 카메라 팔이 뚫지 않도록 모은 천장(playCeiling) 삼각형. orbit이 참조한다. */
 CameraCeiling cameraCeiling;
 /** Crawl exit shot: a camera in the room the passage opens into, looking at
  * its far mouth, so the player sees the doll come out (behind it the wall it
  * crawls through leaves no room). Chosen once per crawl; held after standing
  * up until the orbit camera has room behind the doll or the player turns the view. */
 struct CrawlExitShot { int link = -1; bool reverse = false, valid = false, cut = false, snapped = false; Vector3 eye, aim, travel, last, stood; float hold = -1.0f, yaw = 0.0f, pitch = 0.0f; };
 CrawlExitShot crawlExit;
 CrawlExitShot ChooseCrawlExitShot(int link, bool reverse) const;
 /** Crawl cutaway: an enclosed duct's own lid (art above the doll's back along
  * the passage) is hidden while crawling, and stops blocking the camera, so the
  * camera stays above and looks down into the duct instead of squeezing in. */
 std::map<int, std::vector<ObjectID>> crawlLids; // per passage, found on first use
 int crawlCutawayLink = -1;
 const std::vector<ObjectID>& CrawlLids(int link);
 void SetCrawlCutaway(int link);
 void CacheScenarioVisuals();
 void ReleaseScenarioUi();
 void DrawScenarioMenu();
 void ResumeScenarioGuide();
 ScenarioPresentation::Goal CurrentScenarioGoal();
 // B1F LV02 play-flow stage: {code, place, objective} as in the LV02 play HTML.
 std::array<std::string, 3> Lv02Stage();
 std::string Lv02CheckpointLabel() const;
 // Presentation/practice only: deliberately excluded from checkpoints and LAN.
 bool scenarioMoreControls = false;
 bool scenarioShowObjective = false;
 bool scenarioDeveloper = false, scenarioPracticeError = false;
 // v5 4.11: Esc opens the menu while the game keeps running (local play only).
 bool scenarioEscMenu = false;
 // v5 4.12: a map / pamphlet / poster read that freezes the game while it is open.
 bool ScenarioMapPaused() const;
 void CloseScenarioRead();
	/** v5 4.8 / 7.3: start and restart light one random foot for the first step. */
	void ApplyFirstFootRule();
	void DrawSoundDebug();
 int scenarioPracticeLast = -1, scenarioPracticeSteps = 0;
 std::string scenarioGuideGoal;
 float scenarioGuideChanged = -100, scenarioLastMoved = 0; Vector3 scenarioGuidePosition;

	GameObject* scenarioAssistVisual = nullptr;
	bool InitializeScenario();
	bool StepScenario(PrototypeCommand& command, float dt);
	void ScenarioEvent(const std::string& event, const std::string& target = "");
	bool ScenarioCondition(const std::string& expression) const;
	// Who drives Stitch this frame (Docs/Stitch_출입제한_설계.md 5.1), highest
	// first. Only Brain steps the AI; the others are scenario overrides.
	enum class StitchControl { Hidden, Script, Knock, AlarmPursuit, BarrierWait, LureSmash, Brain };
	StitchControl CurrentStitchControl() const;
	// sequence|<시퀀스 이름>: 컷신이 게임 Stitch를 직접 움직이고, 끝나면 게임이 그 자리에서 이어 간다(Unreal SetBinding).
	/**
	 * 시퀀스 이름(파일 이름에서 .sequence.json을 뺀 것)이 같은 재생기를 World에서 찾아 Stitch 슬롯과 플레이어 슬롯을 게임 Stitch와 플레이어로 바꿔 끼우고 Play한다.
	 * 시퀀스에 없는 슬롯의 객체는 게임이 계속 맡는다. Stitch를 바꿔 끼웠으면 Stitch를 대본이 맡게 한다.
	 * toEnd면 끝 값까지 적용하고 바로 넘겨받는다(건너뛰기). 재생기가 없거나 두 슬롯이 모두 없으면 경고를 남기고 false다.
	 */
	bool StartScenarioSequence(const std::string& name, bool toEnd, bool holdLastFrame);
	bool ScenarioSequencePlaying();
	bool ScenarioSequenceHoldingLastFrame() const;
	/** 컷신이 끝까지 가게 한다(건너뛰기). 재생 중이 아니면 아무것도 하지 않는다. */
	void SkipScenarioSequence();
	/** 재시작과 체크포인트 복원: 재생 중인 컷신을 그 자리에서 멈추고(값은 되돌리지 않음) 덮어쓰기와 참조를 지운다. */
	void StopScenarioSequence();
	/** 바꿔 끼운 객체의 게임 상태(Stitch 판단 위치, 플레이어 이동 위치)와 방향을 컷신이 루트에 쓴 값으로 맞춘다. 재생이 끝났으면 덮어쓰기를 지우고 재생기 참조를 비운다. */
	void FollowScenarioSequence();
	// 대본이 튼 컷신 재생기의 객체. 재생 중일 때만 값이 있다. 저장하지 않는다.
	std::optional<ObjectID> scenarioSequence;
	// 대본이 튼 컷신이 그 객체를 움직이는 중이다(위치, 방향, 자세는 컷신이 정한다). 재생이 끝나거나 멈추면 false다.
	bool sequenceDrivesMonster = false;
	bool sequenceDrivesPlayer = false;
	// 컷신이 플레이어를 움직이기 직전의 위치와 방향. 컷신이 끝나면 플레이어를 여기로 되돌린다(컷신 트랙의 고정 좌표에 남지 않게).
	std::optional<std::pair<Vector3, float>> sequencePlayerReturn;
	// 대본이 튼 컷신이 밝기를 정하는 맵 조명(ProximityLightComponent가 있는 연결 객체)이다. 재생 중에는 게임 근접 반응을 멈추고,
	// 끝날 때 밝기가 0인 것은 lightoff 플래그로 넘겨받는다. 재생이 끝나거나 멈추면 비운다.
	std::vector<ObjectID> sequenceLights;
	// Stand-off in front of a barrier Stitch cannot pass while the player is
	// beyond it: a never-opened keycard door, or a no-entry room (toilet).
	void StepBarrierWait(float deltaTime);
	// smashloop|<id>: Stitch keeps smashing <id> while he patrols.
	void StepSmashLoop(float deltaTime);
	void StartScenarioKnock(const ContentItem& item, bool trapped = false);
	// v5 5.1.3: knocks that break this door (GameRules normal/reinforcedDoorBreakCount).
	int ScenarioDoorBreakKnocks(const DoorComponent& door) const;
	/** skylight|<id>|<intensity>, fog|<id>|<density>: applies the scenario's values, or the map's own once no flag asks for one (checkpoint restore). */
	void ApplyScenarioEnvironment();
	// Level_Main: a height fog belongs to the floor it stands on (below y -100: B1F).
	// The other floor's fogs are off; this turns back on only the ones it turned off.
	void ApplyFloorFog();
	int floorFogChapter = 0;
	std::vector<ObjectID> floorFogOff;
	std::vector<ObjectID> floorLightsOff; // QA B1-03: point/spot lights of the floor the player is not on
	void ChaseAfterKnock();
	bool ScenarioContains(const ContentItem& item, const Vector3& point) const;
	// True when the play camera sees the point: it projects inside the middle of the
	// screen (tuning lookScreenRadius) and no collider blocking Pawn hides it.
	// target is the looked-at item; hits inside its box count as reaching it.
	bool ScenarioLooking(const ContentItem& target) const;
	ContentGameplayBinding* ScenarioBinding(const std::string& id);
	bool UseScenarioInteraction(ContentGameplayBinding& binding);
	bool UseScenarioDoor(ContentGameplayBinding& binding, float dt);
	// Stitch access (Docs/Stitch_출입제한_설계.md): the one rule for which doors
	// and rooms Stitch may pass, used by patrol filtering, pathing and door use.
	// A door he can never open or break: a keycard door not yet opened by the
	// player, monsterCannotOpen, a closed story shutter, or a door wholly inside
	// a monsterBlocked room (toilet stalls). A room's entrance door is not one.
	bool StitchDoorBlocked(const ContentGameplayBinding& binding) const;
	bool InStitchNoEntry(const Vector3& point) const;
	// The no-entry room (monsterBlocked Area) holding the point, or null.
	const ContentItem* StitchNoEntryRoom(const Vector3& point) const;
	// Path space for Stitch in this state. Only door/shutter obstacles change
	// (navigation-dynamic), so the cached grid is never rebuilt.
	GameplaySpace StitchNavigation(StitchState state) const;
	// The door lies on Stitch's next path segments (within reach), not merely near him.
	bool StitchDoorOnPath(const ContentGameplayBinding& binding) const;
	// Where Stitch heads for a goal: a goal inside a no-entry room becomes the
	// spot just outside that room's nearest entrance door (same floor).
	Vector3 StitchApproach(const Vector3& goal) const;
	// For an entrance door of a no-entry room: the nearest spot outside it where
	// Stitch fits (searched outward and sideways past props). Null otherwise.
	std::optional<Vector3> StitchEntranceSpot(const ContentGameplayBinding& door) const;
	// Level load check: no patrol point, Stitch start, scripted spawn/move or
	// alarm spot inside a no-entry room, and every no-entry entrance has a spot
	// outside he can stand on. Logs each problem; false fails the load.
	bool ValidateStitchAccess() const;
	Vector3 FreeStrandedShutters(const Vector3& monsterPosition);
	// Where Stitch restarts after a death: kept, unless he would be within reach
	// of the respawn; then the farthest clear patrol point / chapter start.
	Vector3 SafeScenarioRestart(const Vector3& monsterPosition, const Vector3& playerPosition) const;
	/** Finds supported, unoccupied space before releasing the hand. Hiding drops
	 * stay outside the table on the approached side and do not activate bait. */
	bool DropScenarioItem(bool activate = true, const HideTableComponent* hidingTable = nullptr);
	std::optional<Vector3> FindItemPlacement(const ContentGameplayBinding& held, Vector3 preferred,
		const ContentGameplayBinding* replacing = nullptr, const HideTableComponent* hidingTable = nullptr) const;
	bool PlaceHeldItem(Vector3 position, bool activate);
	bool SwapHeldItem(ContentGameplayBinding& target);
	/** 손에 든 물건이 머리 위에 얹는 물건(미끼, B1F 배터리)인지. CarriedOnHead 참고. */
	bool HeldItemOnHead() const;
	void ScenarioBreak(const std::string& id);
	void ScenarioRepair(const std::string& id);
	void ApplyRestartPrelude(std::size_t firstRun);
	void FollowScenarioProps();
	void FollowLightStages();
	// 길 안내(NavGuidePointComponent): 지금 안내할 지점을 고르고 도착을 기록한다. 표시가 꺼져 있어도 도착은 기록한다.
	void FollowNavGuide(float dt);
	bool NavGuideCondition(const std::string &text) const;
	// 길 안내 마커와 거리. 표시가 꺼져 있거나 고른 지점이 없으면 숨긴다.
	void DrawNavGuide(float elapsed);
	void RefreshScenarioVisuals();
	void DrawScenario();
	void PresentScenarioCamera();
	void UpdateB1Lighting();
	// 개발자 도구 체크가 바뀌었을 때만 해당 폴더의 오브젝트를 켜고 끈다.
	void UpdateDevContentFolders();
	// 콘텐츠 항목의 실행 루트가 꺼져 있으면 false. 실행 루트가 없는 항목은 true.
	bool ContentRootActive(const ContentItem& item) const;
	void PresentB1Tour();
	int b1LightPhase = -1;
	// 마지막으로 적용한 개발자 콘텐츠 체크 상태(비트 묶음). -1이면 다음 갱신에서 다시 적용한다.
	int devContentFolderState = -1;
	float b1TourDuration = 0;
	Vector3 b1TourStart{};
	float b1TourYaw = 0, b1TourPitch = 0;
	/** 발전기 가동·벨트·경보 반복음을 장치 역할로 찾아 켜고 끈다(층 공통). */
	void PresentScenarioDeviceSounds(bool live);
	/** 작동 조건에 카드(card1·card2)가 든 재사용 제어판은 카드를 리더기에 먼저 대야 열린다.
	 *  아직 대지 않았으면 true. 대면 "<designID>.card" 플래그가 남는다. */
	bool DeviceAwaitsCard(const ContentItem& item) const;
	/** 조건 글에서 card1·card2를 뺀 나머지 조건이 참인지. */
	bool ScenarioConditionWithoutCards(const std::string& expression) const;
	// 시작할 때의 엔진 전체 볼륨이다. 설정 메뉴가 바꾼 값을 종료할 때 이 값으로 되돌린다.
	float masterVolumeBeforePlay = 1.0f;
	// 벨트 신호탑 belt.tower.N이 지난 갱신에 켜져 있었는지 (켜지는 순간 소리용, 1부터 쓴다).
	std::array<bool, 8> beltTowerLit{};
	BabyDollAudio audio;
	std::unique_ptr<CheckpointWriter> checkpointWriter;
	// 세이브 포인트 전용. checkpointWriter의 Poll은 마지막 요청 결과만 알려 주므로 이어하기 저장과 섞지 않는다.
	std::unique_ptr<CheckpointWriter> devCheckpointWriter;
	// 개발자 도구 세이브 포인트: 대본 체크포인트마다 따로 남긴 저장 파일 하나.
	struct DevCheckpointSlot { std::string label; std::string path; };
	std::vector<DevCheckpointSlot> devCheckpoints;
	// 저장했거나 처음 그릴 때 true. 다음에 개발자 도구를 그릴 때 폴더를 다시 읽는다.
	bool devCheckpointsDirty = true;
	// 비어 있지 않으면 다음 Update에서 이 경로의 세이브 포인트로 복구한다.
	std::string devCheckpointRequest;
	// 비어 있지 않으면 다음 Update에서 이 designID의 배치 지점으로 플레이어를 옮긴다.
	std::string devTeleportRequest;
	bool showAllDevTeleportMarkers = false;
	std::string devCheckpointTeleportRequest;
	const char* devCheckpointTeleportError = nullptr;
	// 대본 상태 보기의 플래그, 트리거 이름 검색어다. 개발자 도구 화면에만 쓴다.
	std::string devScenarioFilter;
	// 개발자 도구가 넣은 대본 줄(예: "flag|power|1")이다. 다음 Update에서 실행 하나로 넣고 비운다.
	std::vector<std::string> devScenarioRequests;
	PrototypeInputAdapter inputAdapter;
	InteractionPromptUi interactionPrompt;
	BabyDoll::WidgetLogic::MinigameScreens minigameScreens;
	// 미니게임 화면이 이번 프레임에 쓰는 마우스(UpdateMinigameScreens가 진짜 입력에서만 갱신).
	std::optional<Vector2> minigameMouse;
	bool minigameMouseDown = false;
	BabyDoll::WidgetLogic::MapPlan mapPlan;
	enum class MapClick { None, FloorTab, Close };
	MapClick mapClick = MapClick::None;
	BabyDoll::WidgetLogic::MapView mapView;
	BabyDoll::WidgetLogic::ReadImageView readImageView;
	BabyDoll::WidgetLogic::MenuScreens menuScreens;
	BabyDoll::WidgetLogic::FootTurnView footTurnScreen;
	BabyDoll::WidgetLogic::TutorialView tutorialScreen;
	BabyDoll::WidgetLogic::RearCamView rearCamScreen;
	bool rearCamOverMinigame = false; // QA B1-11: CCTV re-attached over the device minigame window
	BabyDoll::WidgetLogic::TutorialGuide tutorialGuide;
	BabyDoll::WidgetLogic::CinematicHide cinematicHide;
	// 대상 외곽선 요청이다. Apply가 World의 메시 컴포넌트 외곽선 값에 넣는다. 상호작용 안내는 InteractionPromptHighlightOwner 칸을 쓴다.
	InteractionHighlight interactionHighlight;
	static constexpr const char* InteractionPromptHighlightOwner = "interaction";
	InteractionTarget promptActiveTarget;
	float promptPopStart = -100;
	// v5 4.14: input lock while Wake_Up plays (simulation time).
	float wakeLockRemaining = 0;
	// v5 4.14: after a death, sitting at the checkpoint until any key.
	bool respawnWaiting = false;
	// Map values of the sky lights and fogs a scenario changed ("skylight:<id>" / "fog:<id>").
	std::map<std::string, float> scenarioEnvironmentDefaults;
	/** v5 4.14: the start screen (first menu before Start) is showing. */
	bool StartScreenOpen() const;
	/** A saved run for this map exists on disk (start screen Continue). */
	bool HasSavedRun() const;
	// 메뉴의 "저장 지우기" 뒤: 파일은 쓰기 스레드가 지우므로 그동안 저장이 없는 것으로 본다.
	bool savedRunCleared = false;
	GameplaySpace space;
	PhysicsProps physicsProps;
	std::shared_ptr<const Model> boxModel;
	std::shared_ptr<const Model> ringModel;
	std::shared_ptr<const Model> monsterModel;
	GameObject* playerObject = nullptr;
	GameObject* playerVisual = nullptr;
	bool characterHiddenByCamera = false; // camera too close this frame (ThirdPersonCameraComponent)
	GameObject* monsterObject = nullptr;
	GameObject* monsterVisual = nullptr;
	GameObject* soundRing = nullptr;
	// 소음링 재질: [0] 왼발(파란 발), [1] 오른발(빨간 발). 마지막 걸음의 발에 맞춰 바꾼다.
	std::array<std::shared_ptr<const Material>, 2> soundRingMaterials;
	int soundRingFoot = -1;
	CameraComponent* camera = nullptr;
	// 타이틀 화면에서 카메라 노출에 더한 값(EV)과 그 카메라. 게임으로 넘어가면 빼서 원래 노출로 돌린다.
	float titleExposureEV = 0.0f;
	CameraComponent* titleExposureCamera = nullptr;
	// 엔진이 World 갱신 뒤 이 객체의 월드 Transform으로 청취자를 정한다. World 소유이며 앱이 World보다 먼저 참조를 비운다.
	TransformComponent* listenerTransform = nullptr;
	PlayerMoveComponent* player = nullptr;
	HeartComponent* heart = nullptr;
	HearingComponent* hearing = nullptr;
	StitchBrainComponent* brain = nullptr;
	OrbitCameraComponent* orbit = nullptr;
	PoseAnimatorComponent* animator = nullptr;
	RearCameraComponent* rearView = nullptr;
	CaughtCameraComponent* caughtCamera = nullptr;
	VoxelDollComponent* doll = nullptr;
	BabyDollCharacter playerCharacter, stitchCharacter;
	PoseAnimatorComponent* playerAnimator = nullptr;
	GameObject* playerHandAnchor = nullptr;
	std::string_view playerAnimationRole, stitchAnimationRole;
	// 촉수 몬스터(tentacleOut/Loop/In 역할이 있는 stitch 캐릭터) 전환. 대상 애니메이터가 바뀌면 처음부터 다시 판단한다.
	StitchCreatureAnimation creatureAnimation;
	PoseAnimatorComponent* creatureAnimationTarget = nullptr;
	float playerActionRemaining = 0.0f;
	// 테이블이 부서져 굴러 나온 뒤 스티치에게 잡히지 않는 남은 시간.
	float catchGraceRemaining = 0.0f;
	float playerActionLockRemaining = 0.0f;
	std::string_view playerActionKind = "interact";
	bool playerActionRestart = false; // a new accepted interaction replays the interact clip from its start
	float playerWakeRemaining = 0.0f; // authored character: wake-up clip time left after a (re)start
	// Walk clip gating: each accepted foot press plays one half cycle (one foot), then the pose holds.
	int presentedStepCount = 0;
	int pendingStrides = 0;
	float strideRate = 1.0f;
	float sinceStride = 10.0f;
	// Door mashing: the last used door does not take another use until the cooldown ends.
	int doorCooldownIndex = -1;
	float doorCooldownRemaining = 0.0f;
	// A crawl passage used this tick (instant pass-through), for scenario stage checks.
	bool passageUsed = false;
	// Inventory images that failed to load (not retried every frame).
	std::set<std::string> missingInventoryIcons;
	TraversalComponent* traversal = nullptr;
	HandInventoryComponent* inventory = nullptr;
	ObjectSoundComponent* objectSounds = nullptr;
	DoorComponent* exitDoor = nullptr;
	StitchVisualComponent* stitchVisual = nullptr;
	GameObject* stitchVisualObject = nullptr;
	bool useVoxelStitch = true;
	GameObject* secondKeyVisual = nullptr;
	GameObject* secondCarriedKey = nullptr;
	PointLightComponent* caughtLight = nullptr;
	PointLightComponent* playerFillLight = nullptr;
	/** Player local fill as authored on Player.prefab.json (standing pose). Low poses (hidden, crawling)
	    scale its height and range down. Edits made in the inspector during Play become the new standing values. */
	struct PlayerFillAuthored
	{
		Vector3 position;
		float range = 180.0f;
		bool enabled = true;
		Vector3 appliedPosition;
		float appliedRange = 180.0f;
		bool appliedEnabled = true;
	} playerFill;
	float chaseViewWeight = 0.0f;
	std::vector<ProximityLightComponent*> lamps;
	std::vector<ProximityLightRoom> lampRooms;
	std::vector<HideTableComponent*> tables = std::vector<HideTableComponent*>(2,nullptr);
	std::vector<GameObject*> tableVisuals = std::vector<GameObject*>(2,nullptr);
	PrototypeCheckpoint checkpoint;
	EscapeLayout layout;
	EscapeProgress progress;
	GameObject* keyVisual = nullptr;
	GameObject* carriedKeyVisual = nullptr;
	GameObject* doorVisual = nullptr;
	GameObject* escapeVisual = nullptr;
	std::size_t doorObstacle = 0;
	int deaths = 0;
	float clearTime = 0.0f;
	// blackout|seconds|cue (the ending): the screen goes black over seconds and stays black.
	float endingBlackout = 0.0f, endingBlackoutSeconds = 0.0f;
	float soundPulseTime = 0.0f;
	std::array<float, 2> footErrorTime{};
	PrototypeCommand pending;
	Vector3 exitStart;
	// Where the player stood when entering the occupied hiding place: the hiding
	// camera frames them from that side.
	Vector3 hideEntryPosition;
	Vector3 exitDestination;
	Vector3 previousPlayerPosition;
	float previousPlayerYaw = 0.0f;
	Vector3 previousMonsterPosition;
	float previousMonsterYaw = 180.0f;
	float monsterAnimationSpeed = 0.0f;
	// 상행 벨트 등반(Climb) 재생 속도용: 표시 위치로 잰 실제 이동 속도.
	Vector3 climbLastPosition;
	float climbSpeed = 0.0f;
	bool climbWasClimbing = false;
	float audioObstructionTimer = 0.0f;
	bool monsterAudioOccluded = false;
	bool monsterLocomoting = false;
	int occupiedTable = -1;
	// Movement input held while hidden: on release it picks the exit side
	// (relative to the camera); none held = the side the camera faces.
	float hiddenMoveForward = 0.0f, hiddenMoveRight = 0.0f;
	float accumulator = 0.0f;
	float gameTime = 0.0f;
	float exitTime = 0.0f;
	float caughtTime = 0.0f;
	bool caughtByHazard = false;
	float footRadius = 0.0f;
	float soundRadius = 0.0f;
	float monsterScale = 1.0f;
	// Stitch 겉모습의 실제 키(cm). Art 안 모델 원본 높이에 Art 루트까지의 크기를 곱한 값이며 BuildMonster가 정한다. 잡힘 카메라 구도에 쓴다.
	float monsterHeight = 296.0f;
	float visualYawOffset = 0.0f;
	float toastTime = 0.0f;
	std::string toast;
	int inspectClip = 0;
	bool inspect = true;
	bool paused = true;
	bool captured = false;
	bool justCaptured = false;
	bool freeMove = false;
	float footClipRate = 1.0f;
	// v5 7.2·7.3 crawl/hide clips: Crawl_Enter before Hide_Idle / Crawl_Loop, Crawl_Exit after.
	float crawlEnterRemaining = 0.0f, crawlExitRemaining = 0.0f;
	bool wasLowPose = false, wasCrawlPassage = false;
	// v5 4.2: a broken table pushes the player out (Hide_PushOut, 1.5 s); a normal exit is HideExitTime.
	bool exitPushOut = false;
	// 스티치가 숨은 테이블을 내려치는 동안과 부서져 굴러 나오는 동안 쓰는 옆 화면.
	// 내려치기가 시작될 때 한 번 정하고, 구르기가 끝나면 지운다.
	// Camera thud when Stitch's arm lands (StitchImpactShake); Present adds it to the final pose.
	float impactShakeTime = 0.0f, impactShakeScale = 0.0f;
	void StitchImpactShake(const Vector3& at, float scale = 1.0f);
	void ApplyImpactShake(float deltaTime);
	bool smashShotSet = false;
	Vector3 smashShotEye, smashShotAim;
	float exitDuration = 1.0f;
	bool soloControls = false;
	bool previewRear = false;
	bool lightsEnabled = true;
	bool leftFootDown = false;
	bool rightFootDown = false;
	bool physicsHealthy = true;
	bool dropPropsRequested = false;
	bool showDebug = false;
	// 개발자 도구를 열었을 때 화면 왼쪽의 소리 값(속도, 심장, 발소리 반경 등)을 보일지다.
	bool showSoundValues = false;
	// 개발자 도구를 켤 때 커서가 잡혀 있었는지다. 끌 때 되돌리는 데만 쓴다.
	bool capturedBeforeDeveloperTools = false;
	bool aiEnabled = true;
	bool godMode = false;
	// 설정: 추격 중 후방 CCTV 화면을 띄울지. 끄면 캡처도 만들지 않는다.
	bool rearCamEnabled = true;
	// 설정 "내려치기 화면 흔들림"(PlayerUi::smashShake). 기본 켜짐.
	bool smashShakeEnabled = true;
	// 개발자 도구 "길 안내 표시" 체크. 저장하지 않으며 실행할 때마다 꺼진 상태로 시작한다.
	bool navGuideEnabled = false;
	// 개발자 도구 "안내 조명 (V2)" 체크. 맵의 Gameplay/Guide Lights 폴더를 켠다. 저장하지 않는다.
	bool guideLightsEnabled = false;
	// 개발자 도구 "사용설명서 이미지 읽기 (V2)" 체크. 켜면 Read Image 폴더, 끄면 Plain 폴더의 사용설명서를 쓴다.
	bool readImageManualEnabled = false;
	// 지금 안내하는 지점: 위치(바닥), 마커 높이, 남은 거리, 경로를 다시 찾을 때까지 남은 시간, 화면 페이드.
	struct NavGuideTarget {
		bool active = false;
		const void *point = nullptr;
		const void *shown = nullptr; // 페이드 중인 지점 (바뀌면 다시 페이드 인)
		Vector3 position;
		float markerHeight = 100.0f;
		float distanceCm = 0.0f;
		float repath = 0.0f;
		std::vector<Vector3> path;
		float alpha = 0.0f;
	} navGuide;
	// 설정 "플레이어 털"·"스티치 털"(PlayerUi::playerFur · stitchFur). 기본 켜짐.
	// ...Shown은 지금 모델에 적용된 상태다. 모델을 새로 만들면 비워서 다음 프레임에 다시 적용한다.
	bool playerFurEnabled = true, stitchFurEnabled = true;
	std::optional<bool> playerFurShown, stitchFurShown;
	// Player와 Stitch Art 프리팹의 메시 객체마다 만들 때 덮어써 있던 재질(털). 털을 끄면 모델 원래 재질로, 켜면 이 재질로 되돌린다. Initialize마다 비운다.
	std::vector<ArtMaterialRecord> playerArtMaterials, stitchArtMaterials;
	void ApplyFurSettings();
	bool resetRequested = false;
	bool previewCaughtRequested = false;
};
