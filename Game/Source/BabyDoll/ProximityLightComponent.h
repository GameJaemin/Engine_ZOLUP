#pragma once

#include "PrototypeTypes.h"

#include "Component/Component.h"
#include "Core/Math/Matrix4x4.h"
#include "ObjectID.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class Material;
class GameObject;
class ParticleSystemComponent;
class World;

/**
 * 깜빡임 패턴. t초(0부터)의 세기 배율을 돌려준다(꺼짐 0 ~ 순간 과전압 1.3). 2~3초 패턴을 끝없이 되풀이한다.
 * 꺼짐과 켜짐이 불규칙한 길이로 번갈아 오는 시간의 순수 함수라, 같은 seed면 어디서 불러도 같은 모습이다.
 */
float ProximityLightFlickerScale(float t, std::uint32_t seed);

struct ProximityLightNetState
{
	float elapsed = 0, intensity = 0;
	bool dark = false;
};

/** 조명이 꺼지는 기준. Radius: 조명에서 Dark Radius 안. Room: 조명과 스티치가 같은 방 영역(Room Area). */
enum class ProximityLightMode : int { Radius = 0, Room = 1 };

/** 방 영역 하나. 바닥(루트 위치)에서 위로 한 층(storeyHeight) 안의 점을 이 방으로 본다. */
struct ProximityLightRoom
{
	Matrix4x4 toLocal;
	Vector3 halfExtents;
	float floorY = 0.0f;
	float area = 0.0f;
};

/** p가 속한 방의 번호(rooms 안의 위치). 바닥이 가장 가까운(높은) 방, 같으면 작은 방. 없으면 -1. */
int FindProximityLightRoom(const std::vector<ProximityLightRoom>& rooms, const Vector3& p);

/**
 * 스티치가 가까이 있는 동안 계속 깜빡이고, 멀어지면 원래 세기로 돌아오는 조명. 같은 오브젝트의 Point/Spot Light 세기를 바꾼다.
 * 이 컴포넌트가 붙은 조명만 반응한다. 아트가 넣은 조명에 붙이거나 Kit/Lamp 프리팹을 놓는다.
 */
class ProximityLightComponent final : public Component
{
public:
	void SetProximityEnabled(bool value) { proximityEnabled=value; }
	/** monsterRoom: 스티치가 있는 방 번호. Room 모드이고 이 조명의 방이 정해졌을 때만 쓴다. */
	/**
	 * monsterRoom: 스티치가 있는 방 번호(-1이면 방 밖). Room 모드는 같은 방이면 반응하고, Radius 모드도 서로 다른 방이면 반응하지 않는다.
	 * darkWhenIdle: 시나리오로 꺼진 조명(lightoff). 깜빡이지 않을 때 원래 세기 대신 꺼진 채로 둔다. enabled=false와 함께 오면 스티치 곁에서도 꺼져 있다.
	 */
	void Step(const Vector3& monster, float deltaTime, bool enabled, const PrototypeConfig& config = {}, int monsterRoom = -1, bool darkWhenIdle = false);
	void Reset();
	ProximityLightNetState CaptureNetwork() const { return {elapsed, outputIntensity, dark}; }
	void ApplyNetwork(const ProximityLightNetState& state);
	/** 같은 월드의 발광 메시를 연결한다. 재질 순서는 소등/약광/점등이며 상태 변경 때만 교체한다. */
	bool BindEmissiveVisual(GameObject& visual, const std::array<std::shared_ptr<const Material>, 3>& materials);
	/**
	 * 아트 메시를 연결한다: 이 오브젝트와 자식, 부모 자신과 부모의 다른 자식 중 발광 재질 칸이 있는 StaticMesh.
	 * 꺼짐과 깜빡임에서는 발광 칸만 Off Material로, 비었으면 발광을 0으로 둔 원래 재질 사본으로 바꾼다. 연결한 메시 수를 반환한다.
	 */
	int BindArtVisual();
	bool HasVisual() const { return !visualMeshes.empty(); }
	float GetDarkRadius() const { return darkRadius; }
	/** 시나리오 파손(lightsout/darken)이 깜빡이다 꺼지기까지의 시간. 스티치 근접은 쓰지 않는다(계속 깜빡임). */
	float GetFlickerTime() const { return flickerTime; }
	/**
	 * 평소 세기. 조명(Point/Spot Light)의 Intensity가 기준이다. 깜빡이거나 꺼져 있는 동안에는
	 * 깜빡이기 직전에 잡아 둔 값을 돌려준다.
	 */
	float GetBaseIntensity() const;
	bool SetDarkRadius(float value);
	bool SetFlickerTime(float value);
	bool SetBaseIntensity(float value);
	int GetMode() const { return static_cast<int>(mode); }
	bool SetMode(int value);
	ProximityLightMode GetModeEnum() const { return mode; }
	bool GetSwitchArt() const { return switchArt; }
	/** 꺼 두면 스티치가 가까이 와도 그대로다(아트가 맞춘 조명 유지). 시나리오 소등(lightsout/darken)은 그대로 받는다. */
	bool GetReactToStitch() const { return reactToStitch; }
	void SetReactToStitch(bool value) { reactToStitch = value; }
	void SetSwitchArt(bool value) { switchArt = value; }
	const std::string& GetNoiseWav() const { return noiseWav; }
	void SetNoiseWav(std::string value) { noiseWav = std::move(value); }
	float GetNoiseVolume() const { return noiseVolume; }
	bool SetNoiseVolume(float value);
	float GetNoiseMinDistance() const { return noiseMinDistanceCm; }
	bool SetNoiseMinDistance(float value);
	float GetNoiseMaxDistance() const { return noiseMaxDistanceCm; }
	bool SetNoiseMaxDistance(float value);
	const std::shared_ptr<const Material>& GetOffMaterial() const { return offMaterial; }
	void SetOffMaterial(std::shared_ptr<const Material> value) { offMaterial = std::move(value); }
	/** Play 시작 때 정한 이 조명의 방 번호. -1이면 방 밖이라 Room 모드에서도 반경으로 판단한다. */
	void SetRoom(int value) { room = value; }
	int GetRoom() const { return room; }
	bool IsDark() const { return dark; }
	float GetOutputIntensity() const { return outputIntensity; }
	/** 깜빡이기 시작한 지 t초일 때의 조명 세기. 스티치 근접과 시나리오 파손(lightsout/darken)이 같이 쓴다. */
	float FlickerIntensityAt(float t) const;
	/** 임시 스파크: 깜빡임이 다시 켜지는 순간마다 한 번씩 튄다. */
	bool GetSparks() const { return sparks; }
	void SetSparks(bool value) { sparks = value; }
	/**
	 * 스파크 방출기를 연결한다. 이 오브젝트·자식에 에디터로 놓은 ParticleSystemComponent가 있으면 그것을 쓰고,
	 * 없으면 임시 스파크 에셋으로 이 오브젝트에 하나 붙인다(Play 월드 전용). 연결했으면 true.
	 */
	bool BindSpark();
	/** 지난 갱신에서 스파크를 튀겼으면 true를 한 번 돌려준다(스파크 소리용). */
	bool TakeSparkFired() { const bool fired = sparkFired; sparkFired = false; return fired; }
	/** 다음 갱신에서 스파크를 한 번 터뜨린다(시나리오 lightoff로 꺼지는 순간). "spark" 소리는 내지 않는다. */
	void RequestSparkBurst() { sparkBurstRequested = true; }

private:
	std::uint32_t FlickerSeed() const;
	ObjectID spark;
	bool sparks = true;
	bool sparkLit = true;
	bool sparkFired = false;
	bool sparkBurstRequested = false;
	bool proximityEnabled=true;
	void ApplyOutput();
	/** 깜빡임·소등을 시작하기 전에 조명의 현재 세기를 평소 세기로 잡아 두고, 이후 조명 세기를 이 컴포넌트가 쓴다. */
	void BeginDrive();
	// true인 동안만 조명 세기를 덮어쓴다. 평소에는 조명의 Intensity를 그대로 둔다(인스펙터 수정이 바로 보인다).
	bool driving = false;
	std::vector<ObjectID> visualMeshes;
	// 3재질 모드(그레이박스 램프)면 visualMaterials, 아트 모드면 메시별 원래 덮어쓴 재질 목록(artOnMaterials, 원소는 슬롯 순서)과
	// 발광 칸만 꺼진 재질로 바꾼 목록(artOffMaterials). 아트 모드의 visualMeshes에는 발광 칸이 있는 메시만 든다.
	std::array<std::shared_ptr<const Material>, 3> visualMaterials;
	std::vector<std::vector<std::shared_ptr<const Material>>> artOnMaterials;
	std::vector<std::vector<std::shared_ptr<const Material>>> artOffMaterials;
	bool artVisual = false;
	int appliedVisualLevel = -1;
	ProximityLightMode mode = ProximityLightMode::Radius;
	bool switchArt = true;
	bool reactToStitch = true;
	// Empty WAV uses the shared lamp noise. Defaults preserve existing maps.
	std::string noiseWav;
	float noiseVolume = 0.22f;
	float noiseMinDistanceCm = 200.0f;
	float noiseMaxDistanceCm = 1400.0f;
	std::shared_ptr<const Material> offMaterial;
	int room = -1;
	float darkRadius = 1500.0f;
	float flickerTime = 1.2f;
	float baseIntensity = 2.8f;
	float elapsed = 0.0f;
	float outputIntensity = 2.8f;
	bool dark = false;
};

/** 게임 소유 타입의 Inspector/스냅샷 속성을 엔진 등록부에 연결한다. */
bool RegisterPrototypeLightType();
