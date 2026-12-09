#pragma once
#include "PlayerMoveComponent.h"
#include "Component/Component.h"
#include <optional>

enum class TraversalKind { Ladder, Crawl, Bar };
struct TraversalLink
{
	TraversalKind kind = TraversalKind::Ladder;
	Vector3 start;
	Vector3 end;
	Vector3 cameraPosition;
	float width = 180.0f;
	Vector3 exitOffset;
	Vector3 cameraTarget;
	float cameraFov=65.0f;
	float cameraFollowHeight=60.0f;
	float ladderFacingYaw=0.0f;
	float ladderCameraDistance=300.0f;
	// Crawl: the fixed camera stands behind the doorway the player entered and
	// looks down the passage (same direction as the opening), from either end.
	bool cameraAlongPassage=false;
	bool authoredFixedCamera=false;
	float passageCameraDistance=240.0f;
	float passageCameraHeight=130.0f;
};

// Crawl entry zone: a box in front of each passage opening (cm). The player
// may use the passage while standing anywhere inside it (including pressed
// against the opening) and looking into the passage.
struct CrawlEntryZone
{
	float depth = 90.0f;      // out from the opening
	float inside = 40.0f;     // into the opening
	float halfWidth = 50.0f;  // to each side of the passage axis
	float height = 100.0f;    // vertical tolerance
	float facingDegrees = 55.0f;
};

struct TraversalCameraShot
{
	Vector3 position;
	Vector3 target;
	float fov=65.0f;
	float framingHeight=0.0f;
};

/** 특수 이동의 위치/발 이력/스태미나만 관리한다. 모델과 카메라는 값을 받아 표현한다. */
struct TraversalNetState
{
	int active = -1, lastFoot = -1, mistakeFoot = -1, slips = 0, floor = 0;
	float progress = 0, targetProgress = 0, stamina = 10, sinceFoot = 0, speed = 0, stumbleTime = 0;
	bool reverse = false, mistake = false;
};

class TraversalComponent final : public Component
{
public:
	std::vector<TraversalLink> links;
	TraversalNetState CaptureNetwork() const { return {active, lastFoot, mistakeFoot, slips, floor, progress, targetProgress, stamina, sinceFoot, speed, stumbleTime, reverse, mistake}; }
	void ApplyNetwork(const TraversalNetState& value)
	{
		active = value.active; lastFoot = value.lastFoot; mistakeFoot = value.mistakeFoot; slips = value.slips; floor = value.floor; progress = value.progress; targetProgress = value.targetProgress; stamina = value.stamina; sinceFoot = value.sinceFoot; speed = value.speed; stumbleTime = value.stumbleTime; reverse = value.reverse; mistake = value.mistake;
	}
	int Find(const Vector3& position, float yaw, const GameplaySpace* space=nullptr) const;
	bool Begin(int index, PlayerMoveComponent& player, const PrototypeConfig& config = {}, const GameplaySpace* space=nullptr);
	/** 기어가기 진입구 앞 상자 영역 안에서 view가 통로 안쪽을 향하면 정렬값(cos)을, 아니면 nullopt를 돌려준다. */
	std::optional<float> EntryZoneFacing(int index, const Vector3& position, const Vector3& view, const CrawlEntryZone& zone) const;
	bool CanBegin(int index, const PlayerMoveComponent& player, const PrototypeConfig& config = {}, const GameplaySpace* space=nullptr) const;
	bool Leave(PlayerMoveComponent& player, const GameplaySpace& space, const PrototypeConfig& config = {});
	/** 진행 중인 기어가기 통로를 반대편 끝에서 바로 나온다. 출구가 막혀 있으면 아무것도 바꾸지 않고 false다. */
	bool PassThrough(PlayerMoveComponent& player, const GameplaySpace& space, const PrototypeConfig& config = {});
	void Step(const PrototypeCommand& command, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space, PlayerMoveComponent& player);
	void Reset(float capacity=10.0f) { active = -1; progress = sinceFoot = stumbleTime = 0.0f; stamina=capacity; lastFoot = -1; slips = 0; }
	bool IsActive() const { return active >= 0; }
	bool IsHidden() const { return active >= 0 && links[active].kind != TraversalKind::Ladder; }
	bool UsesFixedCamera() const { return active >= 0 && (links[active].authoredFixedCamera || links[active].kind == TraversalKind::Crawl || (links[active].kind == TraversalKind::Ladder && reverse)); }
	std::optional<TraversalCameraShot> GetCameraShot(const Vector3& playerPosition) const;
	const TraversalLink* GetLink() const { return active >= 0 ? &links[active] : nullptr; }
	float GetStamina() const { return stamina; }
	float GetSpeed() const { return speed; }
	bool MadeMistake() const { return mistake; }
	int GetFloor() const { return floor; }
	int GetLastFoot() const { return lastFoot; }
	int GetMistakeFoot() const { return mistakeFoot; }
private:
	int active = -1;
	int lastFoot = -1;
	int mistakeFoot = -1;
	int slips = 0;
	int floor = 0;
	float progress = 0.0f;
	float targetProgress=0.0f;
	float stamina = 10.0f;
	float sinceFoot = 0.0f;
	float speed = 0.0f;
	bool reverse = false;
	bool mistake = false;
	float stumbleTime=0.0f;
};
