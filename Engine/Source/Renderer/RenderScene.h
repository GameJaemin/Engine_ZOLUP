#pragma once

#include "Core/Math/AABB.h"
#include "Core/Math/Vector3.h"
#include "DataHub_RTB.h"
#include "DataHub_Types.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/FurRendering.h"
#include "Renderer/LocalLightGrid.h"
#include "Renderer/ParticleRendering.h"
#include "Renderer/SceneShadowAtlases.h"

#include <DirectXMath.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class ExponentialHeightFogComponent;
class LightComponent;
class Material;
class ParticleSystemComponent;
class PreComputeSlotAllocator;
class ReflectionCaptureComponent;
class SceneCapture2DComponent;
class SkyboxComponent;
class SkyLightComponent;
class StaticMeshComponent;
class TransformComponent;
struct CameraViewInfo;
struct FrameShadowPasses;
struct Frustum;
struct Matrix4x4;
struct ShadowCasterTargets;
struct ToonShadeParameters;
struct ParticleSettings;
struct SceneRenderRequest;
struct SceneView;
enum class SceneViewMode;
struct ViewportRect;
enum class ParticleEmitMode;

enum class FramePreparationResult
{
	Ready,
	SkipFrame,
	Failed
};

struct RenderSceneLocalLight
{
	Hakko::DataHub::DataBox_RenderLight data;
	// LightComponent::CastsShadow다. 파티클 Burst 섬광은 false다.
	bool castShadow = false;
	// 이 조명을 만든 컴포넌트다. 프레임 사이에 같은 조명인지 비교할 때만 쓰며 역참조하지 않는다. 파티클 Burst 섬광은 nullptr이다.
	const LightComponent* source = nullptr;
};

struct RenderSceneLayerLightData
{
	// 슬롯 0은 빈 조명이다. 인덱스 i의 ID와 조명은 슬롯 i + 1에 대응한다.
	std::array<Hakko::DataHub::DataBoxID, RENDER_LIGHT_MAX - 1> ids{};
	std::vector<RenderSceneLocalLight> lights;
	// lights와 같은 순서의 조명으로 만든다. lights를 바꾸는 PrepareLocalLights와 ReleaseLightData가 함께 다시 만든다.
	LocalLightGrid grid;
};

/**
 * 한 World의 렌더링 대상 컴포넌트 목록을 관리한다. 메인 스레드에서 사용하며 World가 소유한다.
 * 정적 메시, 조명 및 스카이박스 컴포넌트는 부착 시 등록하고 소멸 시 스스로 해제한다.
 */
class RenderScene
{
	// 생성과 소멸
public:
	RenderScene() = default;

	RenderScene(const RenderScene&) = delete;
	RenderScene& operator=(const RenderScene&) = delete;
	RenderScene(RenderScene&&) = delete;
	RenderScene& operator=(RenderScene&&) = delete;

	// 정적 메시
public:
	/**
	 * 렌더링 대상으로 추가한다. nullptr이거나 이미 추가한 대상은 무시한다.
	 * 대상은 소멸 전에 RemoveStaticMeshComponent로 제거되어야 한다. 할당 실패 예외는 전파한다.
	 */
	void AddStaticMeshComponent(StaticMeshComponent* component);

	/** 렌더링 대상에서 제거하고 등록한 객체 데이터 ID를 반납한다. 추가하지 않은 대상은 무시한다. */
	void RemoveStaticMeshComponent(StaticMeshComponent* component);

	/** component의 털 묶음이 다음 계산에서 털끝을 쉬는 자리에 놓게 한다. 털 묶음이 없으면 아무것도 하지 않는다. */
	void ResetFurSimulation(const StaticMeshComponent* component);

	/** component의 파티클과 Burst 대기를 다음 PrepareParticleBuffers에서 버리고 빈 버퍼로 다시 시작하게 한다. 버퍼가 없으면 아무것도 하지 않는다. */
	void ResetParticleSimulation(const ParticleSystemComponent* component);

	// 조명
public:
	/**
	 * nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다.
	 * 대상은 소멸 시 RemoveLightComponent로 제거되어야 한다.
	 */
	void AddLightComponent(LightComponent* component);

	/** 등록되지 않은 대상은 무시한다. */
	void RemoveLightComponent(LightComponent* component);

private:
	// 비소유이며 등록 순서를 유지한다.
	std::vector<LightComponent*> lightComponents;

	// 배경
public:
	/** 배경 후보로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddSkyboxComponent(SkyboxComponent* component);

	/** 배경 후보에서 제거한다. 등록되지 않은 대상은 무시한다. */
	void RemoveSkyboxComponent(SkyboxComponent* component);

private:
	/** Sketch 전에 큐브맵 준비에 처음 성공한 활성 후보를 등록 순서대로 찾아 지정한 레이어에 적용한다. 후보가 없으면 backgroundColor(RGB, 0~1)로 채운다. */
	void PrepareBackground(const Vector3& backgroundColor, std::uint8_t layer) const;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<SkyboxComponent*> skyboxComponents;

	// 하늘빛(IBL)
public:
	/** IBL 후보로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddSkyLightComponent(SkyLightComponent* component);

	/** IBL 후보에서 제거한다. 등록되지 않은 대상은 무시한다. */
	void RemoveSkyLightComponent(SkyLightComponent* component);

	/** 범위 IBL 후보로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddReflectionCaptureComponent(ReflectionCaptureComponent* component);

	/** 범위 IBL 후보에서 제거한다. 등록되지 않은 대상은 무시한다. */
	void RemoveReflectionCaptureComponent(ReflectionCaptureComponent* component);

private:
	/**
	 * 지정한 레이어의 IBL을 정한다. viewPosition(월드, cm)이 들어 있는 켜진 ReflectionCapture를 등록 순서대로 먼저 찾고,
	 * 없으면 켜진 첫 SkyLight를 쓴다. 구운 환경이 없거나 준비에 실패한 후보는 건너뛴다. 쓸 후보가 없으면 IBL을 렌더러 기본값(없음)으로 되돌린다.
	 */
	void PrepareEnvironmentLighting(const Vector3& viewPosition, std::uint8_t layer) const;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<SkyLightComponent*> skyLightComponents;
	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<ReflectionCaptureComponent*> reflectionCaptureComponents;

	// 안개
public:
	/** 안개 후보로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddExponentialHeightFogComponent(ExponentialHeightFogComponent* component);

	/** 안개 후보에서 제거한다. 등록되지 않은 대상은 무시한다. */
	void RemoveExponentialHeightFogComponent(ExponentialHeightFogComponent* component);

private:
	/** 등록 순서대로 켜진 첫 안개 컴포넌트의 값을 지정한 레이어의 높이 안개로 적용한다. 없거나 viewMode가 Unlit이면 안개를 끈다. */
	void PrepareFog(SceneViewMode viewMode, std::uint8_t layer) const;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<ExponentialHeightFogComponent*> exponentialHeightFogComponents;

	// 파티클
public:
	/** 방출기로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddParticleSystemComponent(ParticleSystemComponent* component);

	/** 방출기에서 제거하고 만든 파티클 버퍼를 해제한다. 등록되지 않은 대상은 무시한다. */
	void RemoveParticleSystemComponent(ParticleSystemComponent* component);

	/**
	 * 파티클 시간을 deltaSeconds(초)만큼 쌓는다. 시뮬레이션은 다음 PrepareFrame에서 한다. 양수가 아니면 무시한다.
	 * 시간을 쌓지 않은 프레임의 파티클은 멈춘 채로 그려진다. World::Update가 부르고, 멈춘 World를 움직여 보여 줄 쪽은 직접 부른다.
	 */
	void AdvanceParticleTime(float deltaSeconds);

private:
	// 방출기 하나의 GPU 버퍼 상태다.
	struct ParticleBufferEntry
	{
		// 입자 버퍼와 Burst의 번호표, 출생 표 버퍼다. 버퍼 이름은 해제한 이름을 같은 프레임에 다시 쓸 수 없어 매번 새 번호로 만든다.
		// 칸 수 0은 생성에 실패한 것이며 요청 수가 바뀔 때까지 다시 시도하지 않는다. 번호표나 출생 표가 없는 Burst 방출기는 계산하지도 그리지도 않는다.
		ParticleRendering::ParticleBuffers buffers;
		// 이 버퍼를 만들 때 요청한 maxParticles다. 컴포넌트 값과 다르면 다시 만든다.
		int requestedCount = 0;
		// 버퍼를 만들 때의 방출 방식이다(0 = Continuous). 에셋 값과 다르면 다시 만든다. Burst만 번호표와 출생 표 버퍼가 있다.
		ParticleEmitMode emitMode{};
		// 계산 값 DtB_ParticleSim이다. 0이면 아직 만들지 않았다. 한 프레임에 계산하는 레이어는 하나라 레이어별로 나누지 않는다. 버퍼를 해제할 때 함께 지운다.
		Hakko::DataHub::DataBoxID simId = 0;
		// Burst까지 남은 시간(초)이다. 버퍼를 만들 때 간격 하나를 골라 방출기마다 처음 터지는 때가 다르다.
		float secondsUntilNextBurst = 0.0f;
		// 마지막 Burst 뒤 흐른 시간(초)이다. 아직 터진 적이 없으면 비어 있다.
		std::optional<float> secondsSinceLastBurst;
		// 방출기가 마지막으로 활성이던 프레임 뒤 흐른 시간(초)이다. 활성인 프레임에는 0이다. UpdateParticleBursts가 갱신한다.
		float secondsSinceActive = 0.0f;
		// 시뮬레이션하는 레이어에서 이번 Burst에 내보낼 개수다. 0이면 방출하지 않는다.
		int burstCountThisFrame = 0;
		// 이번 Burst 입자의 밝기 배율이다. 소스가 터져 함께 내보낸 연결 Burst만 linkedBurstBrightness이고 나머지는 1이다.
		float burstBrightnessThisFrame = 1.0f;
		// 마지막 Burst가 강한 Burst였으면 true다. 섬광 세기와 연결 방출 개수를 고를 때 쓴다.
		bool lastBurstStrong = false;
		// 직전 Burst 줄 0의 아틀라스 칸 번호다. 섞지 않았거나 아직 터지지 않았으면 -1이다. 버퍼를 다시 만들면 -1로 돌아간다.
		int lastBurstFirstAtlasCell = -1;
		// Pulse 최대 크기(cm)다. 소스가 터진 프레임에 PickPulsePeakSize로 골라 다음 Burst까지 유지한다. 아직 터지지 않았으면 쓰지 않는다.
		float pulsePeakSize = 0.0f;
		// ResetParticleSimulation을 불렀으면 true다. 다음 PrepareParticleBuffers가 이 버퍼를 해제하고 새로 만든다.
		bool needsRebuild = false;
	};

	/**
	 * DataHub 초기화 후 Sketch 전에 호출한다. 등록된 방출기마다 버퍼가 없으면 만들고,
	 * maxParticles가 바뀌었으면 이전 버퍼를 해제하고 새로 만든다. 실패하면 경고를 남기고 그 방출기만 건너뛴다.
	 * 꺼진 객체의 방출기는 버퍼를 해제하므로 다시 켜면 빈 버퍼에서 시작한다.
	 * Burst 방출기는 번호표와 출생 표 버퍼도 함께 만들며, 방출 방식이 바뀌어도 다시 만든다. Pulse 방출기는 maxParticles와 관계없이 1칸짜리 동적 버퍼를 만든다.
	 * ResetParticleSimulation으로 다시 시작을 요청한 방출기도 다시 만든다.
	 */
	void PrepareParticleBuffers();

	/** 항목이 만든 파티클 버퍼, 번호표와 출생 표 버퍼 및 계산 값을 해제한다. 생성에 실패한 버퍼는 건너뛴다. */
	static void ReleaseParticleEntry(const ParticleBufferEntry& entry);

	/**
	 * 버퍼가 있는 방출기의 Burst 타이머를 deltaSeconds(초)만큼 진행하고 이번 프레임에 내보낼지 정한다.
	 * 양수가 아니면(같은 프레임의 다음 레이어, 일시정지) 상태를 그대로 둔다. Burst가 아니거나 Emitting이 꺼진 방출기는 타이머를 멈춘다.
	 */
	void UpdateParticleBursts(float deltaSeconds);
	/**
	 * 쉬는 방출기(비활성이고 이번 프레임에 쏘지 않으며 남은 입자가 모두 죽음)면 true다. 계산 칸도 그리기도 필요 없다.
	 * Burst는 마지막 Burst 뒤 수명과 최대 출생 지연이, Continuous는 비활성이 된 뒤 수명이 지나야 쉰다. Pulse는 쓰지 않는다.
	 */
	static bool IsParticleSystemIdle(const ParticleSystemComponent& component, const ParticleSettings& settings, const ParticleBufferEntry& entry);
	/** component의 burstSource 항목을 찾는다. 같은 World의 독립 Burst 방출기가 아니면(연결 방출기 포함) nullptr이다. */
	const ParticleBufferEntry* FindParticleBurstSource(const ParticleSystemComponent& component) const;
	/** countOverride가 양수면 그 개수를, 아니면 settings의 개수 범위에서 고른 개수를 반환한다. */
	int PickBurstCount(const ParticleSettings& settings, int countOverride);

	/** settings의 두 간격 사이에서 다음 Burst까지의 시간(초)을 고른다. */
	float PickBurstInterval(const ParticleSettings& settings);
	/** Pulse 최대 크기(cm)를 고른다. strong이고 pulseStrongSize가 양수면 그 값, 아니면 sizeMin~sizeMax에서 고른다. */
	float PickPulsePeakSize(const ParticleSettings& settings, bool strong);

	/**
	 * component의 이번 Burst count개 입자의 출생 값을 burstBirths에 채운다(앞의 count줄).
	 * 유효한 출발점을 섞어 settings.burstPointSeparation 이상 떨어진 점을 count개까지 고르고, 입자 i는 고른 점 중 i % 고른 수 번째를 쓴다.
	 * 고른 점이 없으면 emitPosition과 emitDirection(방출기 위치와 위쪽)을 쓴다.
	 * 줄을 settings.burstWaveCount개 물결에 고르게 나눠 섞고, 물결 k의 지연은 물결 k-1의 지연에 간격 하나를 더한 값이다(물결 0은 0).
	 * 같은 물결의 입자들은 settings.burstWaveSpread초에 걸쳐 등간격으로 태어난다. 입자가 하나면 물결 시작 시각에 태어난다.
	 * settings.burstStratifySpeedLife가 켜져 있으면 0~1을 count개 구간으로 나눠 줄마다 섞은 구간 하나에서 속력과 수명 위치를 고른다.
	 * settings.burstShuffleAtlas가 켜져 있고 칸이 2개 이상이면 섞은 칸 번호 묶음을 이어 붙여 줄마다 주고, 줄 0이 lastFirstAtlasCell과 같지 않게 한다.
	 * lastFirstAtlasCell에는 이번 줄 0의 칸 번호를 다시 쓴다(섞지 않으면 -1).
	 */
	void BuildBurstBirths(const ParticleSystemComponent& component, const ParticleSettings& settings, const Vector3& emitPosition, const Vector3& emitDirection, int count, int& lastFirstAtlasCell);

	/**
	 * 버퍼를 만든 방출기를 등록 순서대로 지정한 레이어에 그린다.
	 * deltaSeconds(초)가 양수면 computeSlots에서 칸을 받아 이번 레이어에서 계산하고, 칸을 받지 못한 방출기는 경고 후 계산하지도 그리지도 않는다.
	 * 양수가 아니면(같은 프레임의 다음 레이어, 일시정지) 칸을 받지 않고 그리기만 한다.
	 * Emitting이 꺼진 방출기는 새로 내보내지 않고, 남은 입자가 모두 죽으면(IsParticleSystemIdle) 칸을 받지도 그리지도 않는다. Burst 방출기는 UpdateParticleBursts가 확정한 개수를 한꺼번에 내보낸다.
	 * Pulse 방출기는 계산 칸을 받지 않고, deltaSeconds가 양수일 때 burstSource의 Burst 시각으로 입자 하나를 써서 그린다(Emitting이 꺼지면 크기 0).
	 * view.hiddenGameObjects에 든 객체는 시뮬레이션은 하고 그리지만 않는다.
	 * 쓰지 않은 칸은 부르는 쪽이 computeSlots.DisableUnused로 끈다.
	 */
	void PrepareParticles(const SceneView& view, const Matrix4x4& viewMatrix, float deltaSeconds, PreComputeSlotAllocator& computeSlots, std::uint8_t layer);

	// 아직 시뮬레이션에 쓰지 않은 파티클 시간(초)이다. 이번 프레임에 처음 준비하는 레이어가 가져가고 0으로 비운다.
	float pendingParticleSeconds = 0.0f;
	// Burst를 쏘는 프레임에 BuildBurstBirths가 채우는 출생 표와 출발점 후보다. 할당을 줄이려고 지우지 않고 다시 쓴다. 프레임을 넘겨 읽지 않는다.
	std::vector<ParticleRendering::ParticleBirth> burstBirths;
	std::vector<const TransformComponent*> burstPointCandidates;
	// 물결 시작 지연(초)과 줄마다 섞어 배정한 출생 순번이다. 위와 같이 다시 쓴다.
	std::vector<float> burstWaveDelays;
	std::vector<int> burstBirthOrder;
	// 줄마다의 속력과 수명 구간 번호다. burstStratifySpeedLife가 켜진 Burst에서만 채운다.
	std::vector<int> burstSpeedLifeOrder;
	// 줄마다의 아틀라스 칸 번호와 섞은 칸 묶음 하나다. burstShuffleAtlas가 켜진 Burst에서만 채운다.
	std::vector<int> burstAtlasOrder;
	std::vector<int> burstAtlasCells;
	// Burst 간격, 개수와 출발점 순서를 고른다. 엔진에 공용 난수가 없어 장면마다 하나 둔다.
	std::mt19937 burstRandom{ std::random_device{}() };
	// 지금까지 쌓은 파티클 시간(초)이다. 셰이더 난수 씨앗으로 쓴다.
	double totalParticleSeconds = 0.0;
	// 켜진 방출기가 칸 수를 넘었다고 경고했으면 true다. 칸 수 이하로 돌아오면 false로 되돌려 다음에 넘을 때 다시 경고한다.
	bool hasWarnedParticleSlotLimit = false;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<ParticleSystemComponent*> particleSystemComponents;
	// 키는 비소유다. 컴포넌트 제거 시 항목도 제거한다.
	std::unordered_map<const ParticleSystemComponent*, ParticleBufferEntry> particleBuffers;

	// 털
private:
	// 컴포넌트 하나에서 같은 털 재질을 쓰는 섹션들의 버퍼다. 털 끝 상태가 객체마다 다르므로 메시 에셋이 아니라 컴포넌트마다 둔다.
	struct FurBufferEntry
	{
		// 만들 때의 메시와 털 재질이다. 해제된 에셋 자리에 새 에셋이 같은 주소로 생겨도 같다고 보지 않도록 공유 참조로 든다.
		std::shared_ptr<const StaticMesh> mesh;
		std::shared_ptr<const Material> material;
		// 이 재질을 쓰는 섹션 번호를 오름차순으로 담는다.
		std::vector<std::size_t> sectionIndices;
		// bufferCount가 0이면 만들기에 실패한 것이며 메시, 재질 및 섹션이 바뀔 때까지 다시 시도하지 않는다.
		FurRendering::FurBuffers buffers;
		// 재질 값 DtB_Fur다. 렌더러는 모든 레이어를 준비한 뒤 그리므로, 뷰마다 다른 값을 쓸 수 있게 레이어 번호마다 둔다.
		// 0이면 그 레이어에서 아직 만들지 않았다. 버퍼를 해제할 때 함께 지운다.
		std::array<Hakko::DataHub::DataBoxID, RENDER_LAYER_MAX> furParamsIdsByLayer{};
		// 계산 값 DtB_FurSim이다. 0이면 아직 만들지 않았다. 버퍼를 해제할 때 함께 지운다.
		Hakko::DataHub::DataBoxID simId = 0;
		// 스킨 메시에서 피부 위치만 다시 계산하는 DtB_FurSim이다(dt 0, reset 0). simId와 나눠 같은 프레임 다른 레이어의 시간 값을 덮지 않는다.
		Hakko::DataHub::DataBoxID skinOnlySimId = 0;
		// 계산 결과가 아직 없거나 ResetFurSimulation을 불렀으면 true다. 다음 계산에서 털끝을 쉬는 자리에 놓는다.
		bool needsReset = true;
		// 마지막으로 계산할 때의 셰이더 월드 행렬이다. 시간이 흐르지 않는데 이 값이 바뀌면 털끝을 쉬는 자리로 다시 놓는다.
		DirectX::XMFLOAT4X4 computedWorldMatrix{};
	};

	/**
	 * DataHub 초기화 후 Sketch 전에 호출한다. 컴포넌트마다 실제로 쓰는 재질이 Fur인 섹션을 재질별로 묶어 버퍼를 맞춘다.
	 * 묶음(메시, 재질, 섹션)이 같으면 그대로 두고, 바뀌었으면 이전 버퍼를 해제하고 새로 만든다. 털 값만 바뀐 경우는 버퍼를 다시 만들지 않는다.
	 * 꺼진 객체나 메시가 없는 컴포넌트는 버퍼를 해제하므로 다시 켜면 털이 처음 상태에서 시작한다. 할당 실패 예외는 전파한다.
	 */
	void PrepareFurBuffers();

	/** entries의 버퍼와 DataBox를 모두 해제한다. */
	static void ReleaseFurBufferEntries(const std::vector<FurBufferEntry>& entries);

	/** entries 중 바닥에는 털 모양을 드리우고 자기에게는 몸통 그림자만 받는 털 재질(shadowCast Full, selfShadow Body)이 있는지다. */
	static bool HasFurBodySelfShadow(const std::vector<FurBufferEntry>& entries);

	/**
	 * entry를 털로 그릴 수 있으면 값을 갱신하고 필요할 때 계산 칸을 받아 털 계산을 꽂은 뒤 셸 요청을 보내고 true를 반환한다.
	 * 계산은 시간이 흐른 레이어(deltaSeconds가 양수), 결과가 아직 없거나 리셋을 요청했을 때, 시간이 멈췄는데 객체가 움직였을 때 한다.
	 * boneDataId가 0이 아니면(스킨 메시) 그 밖의 레이어에서도 털끝은 두고 피부 위치만 다시 계산한다. 아니면 같은 결과를 그리기만 한다.
	 * shadowTargets의 그림자 액션(해 그림자 캐스케이드, 로컬 조명 칸)에 셸을 재질의 shadowCast 범위로 보낸다. 그림자를 보내지 못해도 셸은 그린 것으로 본다.
	 * shadowTargets의 털 몸통 칸과, drawBodyShadow면 해 시점 털 몸통 맵에는 재질 설정과 상관없이 피부 겹만 보낸다.
	 * furViewFlags는 털 값에 더할 보기 비트다. FurFlag_ShowMask면 셸을 마스크 흑백으로, FurFlag_Unlit이면 조명 없이 그린다. 그림자는 깊이만 쓰므로 영향이 없다.
	 * 버퍼, DrawProp, 텍스처 조합, 계산 칸 중 하나라도 없으면 false를 반환하며 부르는 쪽이 털 없이 일반 재질로 그린다.
	 * generalId는 그 레이어 첫 털 섹션의 객체 데이터다. 월드 행렬이 객체마다 하나라 계산과 셸 그리기에 같이 쓴다.
	 */
	bool PrepareFurDraw(FurBufferEntry& entry, Hakko::DataHub::DataBoxID generalId, Hakko::DataHub::DataBoxID boneDataId, const DirectX::XMMATRIX& shaderWorldMatrix, float deltaSeconds, const ShadowCasterTargets& shadowTargets, bool drawBodyShadow, std::uint32_t furViewFlags, PreComputeSlotAllocator& computeSlots, std::uint8_t layer);

	/**
	 * Toon 재질 섹션의 툰 값 상자(DtB_Fur)를 toon 값으로 채우고 정점 종류에 맞는 그리기 설정을 outDrawPropID에 넣는다.
	 * toonParamsIds는 그 컴포넌트의 툰 값 상자 ID이며 섹션 번호가 칸 번호다. 모자라면 sectionCount까지 늘리고 sectionIndex 칸을 채운다.
	 * 성공하면 상자 ID를, 그리기 설정이나 상자가 없으면 경고를 남기고 0을 반환한다. 0이면 부르는 쪽이 기본 재질 그리기로 그린다.
	 */
	Hakko::DataHub::DataBoxID PrepareToonDraw(std::vector<Hakko::DataHub::DataBoxID>& toonParamsIds, std::size_t sectionIndex, std::size_t sectionCount, const ToonShadeParameters& toon, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID);

	// 털 몸통 자기 그림자 프리셋(DtB_ShadowPreset) ID다. 처음 켤 때 만들고 ReleaseLightData에서 레이어 칸을 비운 뒤 지운다. 0이면 아직 없다.
	Hakko::DataHub::DataBoxID furBodyShadowPresetId = 0;
	// 계산 칸이 모자라 털을 털 없이 그렸다고 경고했으면 true다. 장면마다 한 번만 경고한다.
	bool hasWarnedFurSlotLimit = false;

	// 캡처
public:
	/** 캡처 후보로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddSceneCaptureComponent(SceneCapture2DComponent* component);

	/** 캡처 후보에서 제거한다. 등록되지 않은 대상은 무시한다. */
	void RemoveSceneCaptureComponent(SceneCapture2DComponent* component);

	/** 준비된 캡처의 요청을 등록 순서대로 outRequests에 추가한다. 요청은 같은 프레임에 소비한다. */
	void CollectCaptureRequests(std::vector<SceneRenderRequest>& outRequests);

private:
	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<SceneCapture2DComponent*> sceneCaptureComponents;

	// Hakko 프레임 준비
public:
	/** DataHub 초기화 후 한 번 호출해 그림자 아틀라스를 만든다. 하나라도 만들지 못하면 false를 반환한다. */
	static bool CreateShadowAtlases(SceneShadowAtlases& outAtlases);

	/**
	 * DataHub 초기화 후 지정한 레이어의 장면을 view의 시점으로 준비한다. viewport는 중간 렌더 타깃 안에서 그릴 픽셀 영역이다.
	 * projectionAspectRatio는 최종 출력 대상의 너비를 높이로 나눈 값이다.
	 * shadowAtlases는 CreateShadowAtlases로 만든 텍스처이며 레이어 0에서만 쓴다. 레이어 0을 준비하기 전에 모든 캐스케이드와 로컬 그림자 출력을 꺼 둔다.
	 * view.debugDraws는 이 레이어에만 덧그리며 같은 프레임의 렌더러 요청 소비까지만 쓴다.
	 * view.hiddenGameObjects에 든 객체의 메시는 이 레이어에서 그리지 않는다.
	 * 파티클은 AdvanceParticleTime으로 쌓인 시간을 이 프레임에 처음 준비하는 레이어에서 진행한다.
	 * 영역 크기가 양수가 아니거나, 투영 비율이 유한한 양수가 아니거나,
	 * 카메라 투영 계산에 실패하면 SkipFrame을 반환한다.
	 * 레이어가 등록되지 않았거나 조명, 리소스 또는 그리기 요청 준비에 실패하면 Failed를 반환한다.
	 * Ready를 반환한 프레임은 Sketch에서 준비한 요청을 소비해야 한다.
	 */
	FramePreparationResult PrepareFrame(const SceneView& view, const ViewportRect& viewport, float projectionAspectRatio, const SceneShadowAtlases& shadowAtlases, std::uint8_t layer);

	// Hakko 메시와 재질 자원 등록
private:
	/**
	 * DataHub 초기화 후 호출한다. 등록된 모든 컴포넌트의 메시, 텍스처 조합, 재질 그리기 설정을 Hakko에 준비한다.
	 * 화면 밖이나 꺼진 객체도 등록 직후 올려, 처음 보이는 프레임에 업로드가 몰리지 않게 한다. 이미 준비한 자원은 재사용한다.
	 * 빈 메시 참조는 건너뛰며 등록에 실패하면 false를 반환한다. 실패 전에 준비한 자원은 유지한다. 경로 변환과 할당 실패 예외는 전파한다.
	 */
	bool PrepareStaticMeshResources();

	// 재질 자원을 준비한 때의 메시와 슬롯별 실제 재질 번호다. 0은 비어 있음이다. 메시나 재질이 바뀌면 PrepareStaticMeshResources가 다시 준비한다.
	struct PreparedMaterialResources
	{
		std::uint64_t meshInstanceID = 0;
		std::vector<std::uint64_t> materialInstanceIDs;
	};

	// Hakko 카메라 준비
	/**
	 * DataHub 초기화 후 Sketch 전에 호출해 지정한 레이어의 카메라 행렬과 월드 위치를 갱신한다.
	 * 행렬은 현재 Hakko 셰이더의 열 단위 저장에 맞춰 전치해 전달한다.
	 * aspectRatio는 최종 출력 대상의 너비를 높이로 나눈 값이다.
	 * 성공하면 outViewProjection에 전치하기 전의 view * projection을 쓴다.
	 * 투영 계산에 실패하면 기존 값을 유지하고 false를 반환한다.
	 */
	bool PrepareCamera(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, Matrix4x4& outViewProjection, std::uint8_t layer);

	// Hakko 전역 조명 준비
	/**
	 * DataHub 초기화 후 Sketch 전에 지정한 레이어의 방향광과 환경광을 갱신한다.
	 * 등록 순서상 처음 방향 조회에 성공한 활성 방향광과 첫 활성 환경광을 각각 사용한다.
	 * 사용할 조명이 없는 종류는 해당 색상의 RGB를 0으로 설정한다. 선택한 방향광의 그림자가 켜져 있으면 그 방향을 반환한다.
	 */
	std::optional<Vector3> PrepareGlobalLight(std::uint8_t layer);

	/**
	 * 선택한 방향광으로 레이어 0의 해 그림자 캐스케이드를 모두 준비한다. shadowDistance는 그림자를 그리는 카메라 깊이의 끝(cm)이며 aspectRatio는 화면 비율이다.
	 * 성공하면 outPasses에 캐스케이드 수와 캐스케이드별 조명 시야를 기록한다. outFurBodyLightViewProj에는 캐스케이드와 별도로 그림자 거리 전체를 덮는 조명 행렬을 쓴다.
	 * 한 캐스케이드라도 켜지 못하면 false를 반환하며 outPasses의 캐스케이드 수는 바꾸지 않는다.
	 */
	bool PrepareDirectionalShadow(const CameraViewInfo& cameraViewInfo, float aspectRatio, const Vector3& lightDirection, float shadowDistance, const Hakko::DataHub::ShadowAtlas& shadowAtlas, FrameShadowPasses& outPasses, DirectX::XMMATRIX& outFurBodyLightViewProj);

	/**
	 * hasBodyFur면 레이어 0의 그림자 프리셋 칸 1(털 프리셋)에 기본 프리셋의 로컬 조명 칸을 복사해 켜고 passes.furPreset을 세운다. PrepareLocalShadows 뒤에 호출한다.
	 * sunViewProj가 있으면 해 시점 털 몸통 맵(로컬 아틀라스 오른쪽 아래 2 x 2 칸)도 준비해 프리셋의 해 그림자 자리가 읽게 하고 passes.furBodySun을 세운다.
	 * 켜지 못한 값은 거짓으로 남으며, 부르는 쪽은 그 프레임에 해당 요청과 프리셋 지정을 하지 않는다.
	 */
	void PrepareFurShadowPreset(bool hasBodyFur, const DirectX::XMMATRIX* sunViewProj, const Hakko::DataHub::ShadowAtlas& localShadowAtlas, FrameShadowPasses& passes);

	/**
	 * 몸통 자기 그림자를 고른 털 섹션이 있고 view에서 숨기지 않은 컴포넌트마다, 메시 경계 상자를 털 길이와 여유만큼 넓혀 furShadowReceivers에 담는다.
	 * 넓힌 상자가 cameraFrustum 밖이면 담지 않는다. 매 프레임 이전 내용을 지운다.
	 */
	void CollectFurShadowReceivers(const SceneView& view, const Frustum& cameraFrustum);

	/**
	 * PrepareFurShadowPreset으로 털 프리셋을 켠 뒤 레이어 0에서 호출한다. 기본 프리셋이 고른 조명 중 시야가 furShadowReceivers에 닿는 조명을
	 * 털 위치에서 잰 밝기와 거리 점수 순으로 점광 1개, 스팟광 6개까지 골라 털 몸통 칸을 켜고, 털 프리셋의 같은 자리가 그 칸을 읽게 한다.
	 * 지난 프레임에 칸을 받은 조명(furBodyShadowLights)은 점수를 FurLocalShadowKeepRatio배로 본다.
	 * 켠 칸은 passes.locals의 furBodyTile에 기록한다. 못 고른 조명은 털 프리셋이 기본 칸을 그대로 읽는다.
	 */
	void PrepareFurLocalShadows(FrameShadowPasses& passes);

	/**
	 * Point와 Spot을 지정한 레이어의 1번부터 63번까지 공유 슬롯에 연결한다.
	 * 후보가 슬롯보다 많으면 카메라 시야에 영향을 줄 수 있는 조명과 예상 기여도가 높은 조명을 우선한다.
	 * 파티클 Burst 섬광(AppendParticleFlashLights)도 같은 후보에 넣는다.
	 * 남는 슬롯은 비운다. 조명 데이터 등록이나 갱신 실패 시 false를 반환한다.
	 */
	bool PrepareLocalLights(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, std::uint8_t layer);

	/**
	 * 마지막 Burst 뒤 flashDuration이 지나지 않은 방출기마다 그 위치에 점광원 하나를 lights에 더한다. 섬광은 그림자를 만들지 않는다.
	 * 세기는 Burst 순간 flashIntensity에서 flashDuration 동안 선형으로 0이 된다. flashIntensity가 0이면 더하지 않는다.
	 */
	void AppendParticleFlashLights(std::vector<RenderSceneLocalLight>& lights) const;

	/**
	 * PrepareLocalLights 뒤 레이어 0에서 호출한다. 기본 그림자 프리셋 0의 로컬 칸을 모두 비운 뒤,
	 * castShadow가 켜지고 범위가 카메라 시야에 닿는 Spot과 Point를 밝기와 거리 점수 순으로 최대 8개(Point는 6개까지) 골라 아틀라스 칸과 프리셋 칸을 채운다.
	 * 채운 칸의 번호와 조명 시야를 outPasses.locals에 기록한다. Point는 6면을 면마다 기록한다. 칸을 켜지 못한 조명은 기록하지 않는다.
	 */
	void PrepareLocalShadows(const CameraViewInfo& cameraViewInfo, const Frustum& cameraFrustum, const Hakko::DataHub::ShadowAtlas& localShadowAtlas, FrameShadowPasses& outPasses);

private:
	// 모든 레이어의 요청을 준비한 뒤 Sketch가 읽으므로 레이어마다 등록 ID를 따로 보관한다.
	std::array<RenderSceneLayerLightData, RENDER_LAYER_MAX> localLightsByLayer;

private:
	// Hakko 그리기 요청 준비
	/**
	 * DataHub 초기화와 메시 준비 성공 후 Sketch 전에 호출한다. 등록된 레이어의 불투명, 투명 및 디버그 요청 목록을 채운다.
	 * 메시와 TransformComponent가 있는 대상의 객체 데이터를 갱신하고 첫 서브메시의 그리기 요청을 추가한다.
	 * 메시 ID는 에셋 경로로 매번 조회하며 재질의 텍스처 조합을 준비해 요청에 연결한다.
	 * 투명 및 포워드 불투명 요청은 경계 상자에 대한 기여도가 큰 로컬 조명을 최대 8개 사용한다.
	 * 투명 요청은 메시 경계 상자 중심의 카메라 공간 Z를 near부터 far 범위의 16비트 정렬 키로 변환한다.
	 * shadowPasses에 방향광이나 로컬 조명 그림자가 있으면 그림자를 드리우는 컴포넌트(CastsShadow)의 불투명 요청을 경계 상자가 캐스케이드 조명 시야에 닿는 해 그림자 캐스케이드와, 경계 상자가 조명 시야에 닿는 로컬 조명 칸에도 제출한다.
	 * view.debugDraws의 메시 외곽선은 그 컴포넌트의 요청을 제출할 때 같은 객체 데이터로 마스크 요청을 추가하며 깊이 검사 없이 그린다.
	 * view.hiddenGameObjects에 든 객체의 메시는 요청을 만들지 않으므로 그림자와 외곽선도 그리지 않는다.
	 * 지정한 레이어의 외곽선 기능은 외곽선이 있을 때만 켠다. 외곽선 색 데이터 등록에 실패하면 경고를 남기고 그 외곽선만 건너뛴다.
	 * 털 섹션은 PrepareFurDraw가 성공하면 재질 묶음마다 셸 요청 하나와 털 그림자로 그리고, 외곽선은 털 계산의 일반 결과 메시(피부 윤곽)로 한 번 보낸다.
	 * furDeltaSeconds(초)는 이 레이어의 털 계산 시간이고, 계산 칸은 computeSlots에서 받는다.
	 * 준비 실패 시 지정한 레이어의 불투명, 투명, 그림자, 디버그 및 외곽선 마스크 요청 목록을 비우고 false를 반환한다.
	 * 요청 생성부터 렌더러의 요청 소비까지 메시, 텍스처와 조합 ID를 재배치하거나 DataHub를 종료하면 안 된다.
	 * 새 텍스처와 조합의 업로드 요청은 같은 프레임에 렌더러가 처리해야 한다.
	 * 경로 변환과 할당 실패 예외는 전파한다.
	 * 재질 미지정은 오류용 조합 0을 사용한다. 색상 텍스처가 없는 재질은 기본 흰색에 재질 색상 계수를 적용한다.
	 * cameraFrustum은 이 레이어 카메라의 시야 평면이다. 스킨과 털이 아닌 메시는 월드 경계 상자가 그 밖이면 메인, 투명 및 외곽선 요청을 보내지 않는다.
	 * 이때도 그림자를 보낼 대상이 있으면 불투명 섹션의 그림자 요청은 보낸다.
	 * shadowPasses.furBodySun이면 그림자 요청을 해 시점 털 몸통 맵에도 보내고(털은 몸통만), shadowPasses.furPreset이면 몸통 자기 그림자를 고른 털 컴포넌트의 섹션이 털 프리셋을 읽게 한다.
	 */
	bool PrepareDrawRequests(const SceneView& view, const Matrix4x4& viewMatrix, const Frustum& cameraFrustum, const FrameShadowPasses& shadowPasses, float furDeltaSeconds, PreComputeSlotAllocator& computeSlots, std::uint8_t layer);

	/** color의 디버그 색 데이터 ID를 찾고 없으면 등록한다. 등록에 실패하면 0을 반환한다. */
	Hakko::DataHub::DataBoxID FindOrAddDebugColorId(const Vector3& color);

public:
	/** 이 장면을 교체할 때 활성 DataHub의 로컬 조명 슬롯과 털 몸통 그림자 프리셋 칸을 비우고 재사용하던 ID를 반환한다. */
	void ReleaseLightData();

	/**
	 * 종료 시 장면 제출을 중단한 뒤 객체, 뼈 행렬, 툰 값 및 디버그 색 데이터 ID, 파티클과 털 버퍼 목록과 메시 경계 상자 캐시를 비운다. 이후 이 장면을 제출하지 않는다.
	 * 실제 객체 데이터, 파티클과 털 버퍼는 DataHub에 남으며 GPU 작업 완료 뒤 DataHub 종료에서 정리한다.
	 */
	void ClearObjectDataIds();

private:
	// 메시 컴포넌트 하나의 렌더 상태다. AddStaticMeshComponent가 만들고 RemoveStaticMeshComponent가 DataBox와 버퍼를 반납한 뒤 지운다.
	// 매 프레임 경로는 이 기록을 차례로 돌며 상태를 바로 읽는다. 기록은 목록 안에서 옮겨질 수 있어 주소를 프레임을 넘겨 들지 않는다.
	struct MeshRenderRecord
	{
		// 비소유다. 컴포넌트는 소멸 전에 RemoveStaticMeshComponent로 기록을 지운다.
		StaticMeshComponent* component = nullptr;
		// 레이어마다 섹션 번호를 칸 번호로 쓰는 객체 데이터 ID다. 객체 데이터에 그 레이어의 조명 슬롯을 넣으므로 레이어로 나눈다.
		// 0은 아직 ID를 받지 않은 칸이다. 메시를 바꿔 섹션이 줄어도 남은 ID는 기록을 지울 때까지 보관한다.
		std::array<std::vector<Hakko::DataHub::DataBoxID>, RENDER_LAYER_MAX> objectDataIdsByLayer;
		// 스킨 메시의 뼈 행렬 데이터 ID다. 0이면 아직 만들지 않았다.
		Hakko::DataHub::DataBoxID boneDataId = 0;
		// Toon 재질 섹션의 DtB_Fur ID다. 섹션 번호가 칸 번호이고 0은 아직 만들지 않은 칸이다. 뷰마다 달라지는 값이 없어 레이어로 나누지 않는다.
		std::vector<Hakko::DataHub::DataBoxID> toonParamsIds;
		// 털 묶음이다. 재질이 처음 나온 섹션 순서이며, 털 재질이 없으면 비어 있다.
		std::vector<FurBufferEntry> furEntries;
		// 등록한 Hakko 메시 ID와, 받을 때의 메시(StaticMesh::GetInstanceID) 및 HakkoResources::UpdateMeshIdVersion 번호다.
		// 다른 메시를 해제하면 Hakko가 이 ID를 옮길 수 있어, 메시나 번호가 다르면 PrepareStaticMeshResources가 다시 받는다.
		std::uint64_t meshIdInstanceID = 0;
		std::uint64_t meshIdVersion = 0;
		Hakko::DataHub::MeshID meshId = 0;
		// 재질 자원을 준비한 때의 메시와 슬롯별 재질 번호다.
		PreparedMaterialResources preparedMaterials;
	};

	/** record가 받은 객체, 뼈 및 툰 데이터 ID와 털 버퍼를 반납하고 비운다. preparedMaterials는 Hakko 자원을 들지 않아 그대로 둔다. */
	static void ReleaseMeshRecord(MeshRenderRecord& record);

	// 추가한 순서를 유지한다. 그리는 순서가 의미를 가질 수 있어 지울 때도 순서를 지킨다.
	std::vector<MeshRenderRecord> meshRecords;
	// 시야 판정, 조명 선택 및 투명 정렬에 쓰는 메시 로컬 경계 상자다. 스킨 메시는 원본 정점 기준이다.
	// 키는 StaticMesh::GetInstanceID()다. 리임포트로 새 에셋이 되면 새 항목을 만든다.
	std::unordered_map<std::uint64_t, AABB> meshBounds;
	// 스킨 메시의 뼈별 정점 상자다. 그릴 때 이번 포즈의 뼈 행렬로 옮겨 합친 상자로 시야를 판정한다. 키는 meshBounds와 같다.
	std::unordered_map<std::uint64_t, std::vector<StaticMeshJointBounds>> meshJointBounds;
	// 털 몸통 칸을 받을 털 컴포넌트의 넓힌 월드 상자(cm)다. CollectFurShadowReceivers가 매 프레임 다시 채우며, 할당을 피하려고 멤버로 둔다.
	std::vector<AABB> furShadowReceivers;
	// 지난 프레임에 털 몸통 칸을 받은 조명이다. 비교만 하고 역참조하지 않는다. PrepareFurLocalShadows가 다시 채우고, Body 털이 없는 프레임에 비운다.
	std::vector<const LightComponent*> furBodyShadowLights;
	// 색별 디버그 색 데이터 ID다. 색 종류가 적다고 보고 순서대로 찾으며 쓴 색의 종류만큼 커진다.
	std::vector<std::pair<Vector3, Hakko::DataHub::DataBoxID>> debugColorIds;
};
