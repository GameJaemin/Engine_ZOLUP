#pragma once

#include "Core/Math/Vector3.h"
#include "DataHub_RTB.h"
#include "DataHub_Types.h"

#include <DirectXCollision.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class ExponentialHeightFogComponent;
class GameObject;
class LightComponent;
class ParticleSystemComponent;
class ReflectionCaptureComponent;
class SceneCapture2DComponent;
class SkyboxComponent;
class SkyLightComponent;
class StaticMeshComponent;
struct CameraViewInfo;
struct DebugDrawList;
struct Matrix4x4;
struct SceneRenderRequest;
struct ViewportRect;

namespace Hakko::DataHub
{
	struct ShadowAtlas;
}

enum class FramePreparationResult
{
	Ready,
	SkipFrame,
	Failed
};

struct RenderSceneLayerLightData
{
	// 슬롯 0은 빈 조명이다. 인덱스 i의 ID와 조명은 슬롯 i + 1에 대응한다.
	std::array<Hakko::DataHub::DataBoxID, RENDER_LIGHT_MAX - 1> ids{};
	std::vector<Hakko::DataHub::DataBox_RenderLight> lights;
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

private:
	// 비소유이며 추가한 순서를 유지한다.
	std::vector<StaticMeshComponent*> staticMeshComponents;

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
	/** Sketch 전에 큐브맵 준비에 처음 성공한 활성 후보를 등록 순서대로 찾아 지정한 레이어에 적용한다. 후보가 없으면 단색 배경을 사용한다. */
	void PrepareBackground(std::uint8_t layer) const;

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
	/** 등록 순서대로 켜진 첫 안개 컴포넌트의 값을 지정한 레이어의 높이 안개로 적용한다. 없으면 안개를 끈다. */
	void PrepareFog(std::uint8_t layer) const;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<ExponentialHeightFogComponent*> exponentialHeightFogComponents;

	// 파티클
public:
	/** 방출기로 추가한다. nullptr와 중복 등록은 무시한다. 할당 실패 예외는 전파한다. */
	void AddParticleSystemComponent(ParticleSystemComponent* component);

	/** 방출기에서 제거하고 만든 파티클 버퍼를 해제한다. 등록되지 않은 대상은 무시한다. */
	void RemoveParticleSystemComponent(ParticleSystemComponent* component);

	/** layer의 파티클 계산 칸을 firstSlot부터 끝까지 끈다. 칸 설정은 다시 보내기 전까지 레이어에 남으므로 쓰지 않는 칸에 부른다. */
	static void DisableParticleSimulations(std::uint8_t layer, std::uint8_t firstSlot);

private:
	// 방출기 하나의 GPU 버퍼 상태다.
	struct ParticleBufferEntry
	{
		// DataHub에 등록한 이름이다. 해제한 이름은 같은 프레임에 다시 쓸 수 없어 매번 새 번호로 만든다.
		std::wstring name;
		// 이 버퍼를 만들 때 요청한 maxParticles다. 컴포넌트 값과 다르면 다시 만든다.
		int requestedCount = 0;
		// 렌더러가 64의 배수로 올린 실제 칸 수다. 0이면 생성에 실패한 것이며 요청 수가 바뀔 때까지 다시 시도하지 않는다.
		std::uint32_t bufferCount = 0;
	};

	/**
	 * DataHub 초기화 후 Sketch 전에 호출한다. 등록된 방출기마다 버퍼가 없으면 만들고,
	 * maxParticles가 바뀌었으면 이전 버퍼를 해제하고 새로 만든다. 실패하면 경고를 남기고 그 방출기만 건너뛴다.
	 * 꺼진 객체의 방출기는 버퍼를 해제하므로 다시 켜면 빈 버퍼에서 시작한다.
	 */
	void PrepareParticleBuffers();

	/**
	 * 버퍼를 만든 방출기를 등록 순서대로 최대 RENDER_BUILTIN_PRECOMPUTE_MAX개까지 지정한 레이어에 그린다. 넘친 방출기는 경고 후 그리지 않는다.
	 * 이 프레임에 처음 준비하는 레이어면 시뮬레이션 칸도 채우고, 아니면 칸을 끈다.
	 * Emitting이 꺼진 방출기는 새로 내보내지 않는다. hiddenGameObjects에 든 객체는 시뮬레이션은 하고 그리지만 않는다.
	 * 칸 설정은 레이어에 남으므로 쓰지 않는 칸까지 매번 모두 덮어쓴다.
	 */
	void PrepareParticles(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, const std::unordered_set<const GameObject*>& hiddenGameObjects, float elapsedSeconds, std::uint8_t layer);

	// 파티클 시뮬레이션을 마지막으로 진행한 elapsedSeconds다. 비어 있으면 아직 한 번도 진행하지 않았다.
	std::optional<float> lastParticleSeconds;
	// 켜진 방출기가 칸 수를 넘었다고 경고했으면 true다. 칸 수 이하로 돌아오면 false로 되돌려 다음에 넘을 때 다시 경고한다.
	bool hasWarnedParticleSlotLimit = false;

	// 비소유이며 등록 순서를 유지한다. 각 컴포넌트는 소멸 시 목록에서 자신을 제거한다.
	std::vector<ParticleSystemComponent*> particleSystemComponents;
	// 키는 비소유다. 컴포넌트 제거 시 항목도 제거한다.
	std::unordered_map<const ParticleSystemComponent*, ParticleBufferEntry> particleBuffers;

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
	/**
	 * DataHub 초기화 후 지정한 레이어의 장면을 준비한다. viewport는 중간 렌더 타깃 안에서 그릴 픽셀 영역이다.
	 * projectionAspectRatio는 최종 출력 대상의 너비를 높이로 나눈 값이다.
	 * shadowAtlas는 레이어 0에서 사용하는 등록된 방향광 깊이 텍스처다. 레이어 0을 준비하기 전에 캐스케이드 0을 꺼 둔다.
	 * debugDraws는 이 레이어에만 덧그리며 같은 프레임의 렌더러 요청 소비까지만 쓴다.
	 * hiddenGameObjects에 든 객체의 메시는 이 레이어에서 그리지 않는다.
	 * elapsedSeconds는 엔진 시작부터 흐른 시간(초)이며 같은 프레임의 모든 레이어에 같은 값을 넘긴다. 파티클은 이 값이 바뀐 첫 레이어에서만 시간을 진행한다.
	 * 영역 크기가 양수가 아니거나, 투영 비율이 유한한 양수가 아니거나,
	 * 카메라 투영 계산에 실패하면 SkipFrame을 반환한다.
	 * 레이어가 등록되지 않았거나 조명, 리소스 또는 그리기 요청 준비에 실패하면 Failed를 반환한다.
	 * Ready를 반환한 프레임은 Sketch에서 준비한 요청을 소비해야 한다.
	 */
	FramePreparationResult PrepareFrame(const CameraViewInfo& cameraViewInfo, const ViewportRect& viewport, float projectionAspectRatio, const Hakko::DataHub::ShadowAtlas& shadowAtlas, const DebugDrawList& debugDraws, const std::unordered_set<const GameObject*>& hiddenGameObjects, float elapsedSeconds, std::uint8_t layer);

	// Hakko 메시 등록
private:
	/**
	 * DataHub 초기화 후 호출한다. 등록된 컴포넌트의 메시를 Hakko에 등록하고 이미 등록한 메시는 재사용한다.
	 * 빈 메시 참조는 건너뛰며 에셋 경로가 비어 있거나 등록에 실패하면 false를 반환한다.
	 * 같은 에셋 경로는 같은 메시로 취급하며 이름 조회로 등록 여부를 판단한다.
	 * 실패 전에 등록한 메시는 유지한다. 경로 변환과 할당 실패 예외는 전파한다.
	 */
	bool PrepareStaticMeshes();

	// Hakko 카메라 준비
	/**
	 * DataHub 초기화 후 Sketch 전에 호출해 지정한 레이어의 카메라 행렬과 월드 위치를 갱신한다.
	 * 행렬은 현재 Hakko 셰이더의 열 단위 저장에 맞춰 전치해 전달한다.
	 * aspectRatio는 최종 출력 대상의 너비를 높이로 나눈 값이다.
	 * 투영 계산에 실패하면 기존 값을 유지하고 false를 반환한다.
	 */
	bool PrepareCamera(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, std::uint8_t layer);

	// Hakko 전역 조명 준비
	/**
	 * DataHub 초기화 후 Sketch 전에 지정한 레이어의 방향광과 환경광을 갱신한다.
	 * 등록 순서상 처음 방향 조회에 성공한 활성 방향광과 첫 활성 환경광을 각각 사용한다.
	 * 사용할 조명이 없는 종류는 해당 색상의 RGB를 0으로 설정한다. 선택한 방향광이 있으면 그 방향을 반환한다.
	 */
	std::optional<Vector3> PrepareGlobalLight(std::uint8_t layer);

	/** 선택한 방향광으로 기본 레이어의 캐스케이드 0을 준비한다. splitEnd는 화면 카메라 공간의 깊이 끝이며 단위는 cm다. */
	bool PrepareDirectionalShadow(const CameraViewInfo& cameraViewInfo, const Vector3& lightDirection, float splitEnd, const Hakko::DataHub::ShadowAtlas& shadowAtlas);

	/**
	 * Point와 Spot을 지정한 레이어의 1번부터 63번까지 공유 슬롯에 연결한다.
	 * 후보가 슬롯보다 많으면 카메라 시야에 영향을 줄 수 있는 조명과 예상 기여도가 높은 조명을 우선한다.
	 * 남는 슬롯은 비운다. 조명 데이터 등록이나 갱신 실패 시 false를 반환한다.
	 */
	bool PrepareLocalLights(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, std::uint8_t layer);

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
	 * 지정한 레이어에 방향광 그림자가 활성화되면 불투명 요청을 그 레이어의 캐스케이드 0에도 제출한다.
	 * debugDraws의 메시 외곽선은 그 컴포넌트의 요청을 제출할 때 같은 객체 데이터로 마스크 요청을 추가하며 깊이 검사 없이 그린다.
	 * hiddenGameObjects에 든 객체의 메시는 요청을 만들지 않으므로 그림자와 외곽선도 그리지 않는다.
	 * 지정한 레이어의 외곽선 기능은 외곽선이 있을 때만 켠다. 외곽선 색 데이터 등록에 실패하면 경고를 남기고 그 외곽선만 건너뛴다.
	 * 준비 실패 시 지정한 레이어의 불투명, 투명, 그림자, 디버그 및 외곽선 마스크 요청 목록을 비우고 false를 반환한다.
	 * 요청 생성부터 렌더러의 요청 소비까지 메시, 텍스처와 조합 ID를 재배치하거나 DataHub를 종료하면 안 된다.
	 * 새 텍스처와 조합의 업로드 요청은 같은 프레임에 렌더러가 처리해야 한다.
	 * 경로 변환과 할당 실패 예외는 전파한다.
	 * 재질 미지정은 오류용 조합 0을 사용한다. 색상 텍스처가 없는 재질은 기본 흰색에 재질 색상 계수를 적용한다.
	 */
	bool PrepareDrawRequests(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, bool hasDirectionalShadow, const DebugDrawList& debugDraws, const std::unordered_set<const GameObject*>& hiddenGameObjects, std::uint8_t layer);

	/** color의 디버그 색 데이터 ID를 찾고 없으면 등록한다. 등록에 실패하면 0을 반환한다. */
	Hakko::DataHub::DataBoxID FindOrAddDebugColorId(const Vector3& color);

public:
	/** 이 장면을 교체할 때 활성 DataHub의 로컬 조명 슬롯을 비우고 재사용하던 ID를 반환한다. */
	void ReleaseLightData();

	/**
	 * 종료 시 장면 제출을 중단한 뒤 객체, 뼈 행렬 및 디버그 색 데이터 ID, 파티클 버퍼 목록과 메시 경계 상자 캐시를 비운다. 이후 이 장면을 제출하지 않는다.
	 * 실제 객체 데이터와 파티클 버퍼는 DataHub에 남으며 GPU 작업 완료 뒤 DataHub 종료에서 정리한다.
	 */
	void ClearObjectDataIds();

private:
	// 각 레이어의 객체 데이터에 그 레이어의 조명 슬롯을 저장한다. 컴포넌트 키는 비소유다.
	// 값은 섹션 번호 순서인 객체 데이터 ID이며, 메시를 바꿔 섹션이 줄어도 남은 ID는 컴포넌트를 제거할 때까지 보관한다.
	std::array<std::unordered_map<const StaticMeshComponent*, std::vector<Hakko::DataHub::DataBoxID>>, RENDER_LAYER_MAX> objectDataIdsByLayer;
	// 스킨 메시 컴포넌트별 뼈 행렬 데이터 ID다. 키는 비소유이며 컴포넌트 제거 시 항목도 제거해야 한다.
	std::unordered_map<const StaticMeshComponent*, Hakko::DataHub::DataBoxID> boneDataIds;
	// 조명 선택 및 투명 정렬에 쓰는 메시 로컬 경계 상자다. 스킨 메시는 원본 정점 기준이다.
	std::unordered_map<Hakko::DataHub::MeshID, DirectX::BoundingBox> meshBounds;
	// 색별 디버그 색 데이터 ID다. 색 종류가 적다고 보고 순서대로 찾으며 쓴 색의 종류만큼 커진다.
	std::vector<std::pair<Vector3, Hakko::DataHub::DataBoxID>> debugColorIds;
};
