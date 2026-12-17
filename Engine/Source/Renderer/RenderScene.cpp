#include "RenderScene.h"

#include "AssetManager.h"
#include "Camera/CameraViewInfo.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/ExponentialHeightFogComponent.h"
#include "Component/LightComponent.h"
#include "Component/ParticleSystemComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/ReflectionCaptureComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Component/SkinComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Frustum.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Matrix4x4.h"
#include "GameObject.h"
#include "HakkoResources.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/DebugDrawList.h"
#include "Renderer/Material.h"
#include "Renderer/PreComputeSlotAllocator.h"
#include "Renderer/SceneRenderRequest.h"
#include "Renderer/ViewportRect.h"
#include "Texture/BakedEnvironment.h"
#include "Texture/Texture2D.h"
#include "Texture/TextureCube.h"

#include "DataHub.h"
#include "DataHub_DataBoxCustomizer.h"
#include "DataHub_Interface.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
	// 로컬 조명 그림자가 쓰는 로컬 아틀라스 칸이다(칸 배치는 아래 LocalShadowAtlasGrid 설명).
	// 점광 그림자의 시작 칸이다. 셰이더가 시작 칸 + 면 번호로 읽으므로 6칸이 번호상 이어져야 한다(0~35).
	constexpr std::array<std::uint16_t, 6> PointShadowFirstTiles = { 0, 6, 12, 18, 24, 30 };
	constexpr std::size_t PointShadowFaceCount = 6;
	// 스팟광 그림자가 쓰는 칸이다. 점광 칸(0~35) 바로 뒤에 붙여 털 몸통 전용 점광이 쓸 연속 6칸(48~53)을 남긴다.
	constexpr std::array<std::uint16_t, 12> SpotShadowTiles = { 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47 };
	// 한 프레임에 그릴 수 있는 로컬 그림자 칸 수다. 점광은 면마다 한 칸을 쓴다.
	constexpr std::size_t LocalShadowViewMax = PointShadowFirstTiles.size() * PointShadowFaceCount + SpotShadowTiles.size();
	// 털 몸통 전용 칸이다. 털 캐릭터를 비추는 로컬 조명을 같은 시야로 털 없이 한 번 더 그린다. 점광은 1개(48~53), 스팟광은 6개까지다.
	constexpr std::uint16_t FurLocalPointShadowFirstTile = 48;
	constexpr std::array<std::uint16_t, 6> FurLocalSpotShadowTiles = { 56, 57, 58, 59, 60, 61 };
	constexpr std::size_t FurLocalShadowViewMax = PointShadowFaceCount + FurLocalSpotShadowTiles.size();
	// 털 몸통 칸을 고를 때 털 컴포넌트 경계 상자에 털 길이와 함께 더하는 여유(cm)다. 스킨 애니메이션이 바인드 자세 상자 밖으로 나가는 만큼이다.
	constexpr float FurReceiverMarginCm = 50.0f;
	// 지난 프레임에 털 몸통 칸을 받은 조명의 점수에 곱하는 값이다. 새 조명은 이 배율보다 밝아야 자리를 가져가므로 1등이 매 프레임 바뀌어 얼룩이 깜빡이지 않는다.
	// 게임의 근접 조명이 켜진 동안 세기를 0.8~1.3배로 흔들어 같은 조명 두 개의 점수 차가 약 1.6배까지 나므로 그보다 크게 둔다.
	constexpr float FurLocalShadowKeepRatio = 2.0f;
	// 짝이 되는 칸이 없음을 나타내는 칸 번호다. 0은 점광 칸이라 쓸 수 없다.
	constexpr std::uint16_t NoShadowTile = std::numeric_limits<std::uint16_t>::max();
	// 해 그림자 캐스케이드 수다. 렌더러가 받는 최대 수와 같다.
	constexpr std::uint8_t DirectionalCascadeCount = RENDER_BUILTIN_CSM_MAX;
}

/** PrepareFrame이 채워 PrepareDrawRequests에 넘기는 이번 프레임의 그림자 그리기 대상이다. 레이어 0이 아니면 모두 비어 있다. */
struct FrameShadowPasses
{
	struct Local
	{
		// 로컬 그림자 아틀라스의 칸 번호이자 그리기 액션 번호다.
		std::uint16_t tile = 0;
		// 조명 시점의 시야다. 그림자를 드리울 물체를 고를 때 쓴다. 점광은 면마다 하나씩 기록한다.
		Frustum frustum;
		// 같은 조명과 시야로 털을 빼고 한 번 더 그리는 털 몸통 칸이다. 없으면 NoShadowTile이다.
		std::uint16_t furBodyTile = NoShadowTile;
	};

	// PrepareLocalShadows가 기본 프리셋에 칸을 준 조명이다. 털 몸통 칸은 이 요청을 복사해 프리셋 칸과 칸 번호만 바꾼다.
	struct ShadowLight
	{
		// 기반 타입(RenderTransferBox)의 생성자가 protected라 빈 중괄호로 초기화할 수 없어 기본 생성자로 만든다.
		Hakko::DataHub::RTB_SetShadowLocal request;
		// 이 조명의 시야가 locals에서 시작하는 위치다. 스팟은 1개, 점광은 면마다 6개다.
		std::size_t firstLocal = 0;
		// localLightsByLayer[0].lights 안의 위치다. 털 위치에서의 밝기를 잴 때 쓴다.
		std::size_t lightIndex = 0;
	};

	// 이번 프레임에 준비한 해 그림자 캐스케이드 수다. 0이면 해 그림자가 없다.
	std::uint8_t cascadeCount = 0;
	// 캐스케이드별 조명 시야다. 앞 cascadeCount개만 쓴다. 그림자를 드리울 물체를 고를 때 쓴다.
	std::array<Frustum, DirectionalCascadeCount> cascadeFrustums{};
	// 해 시점 털 몸통 맵을 이번 프레임에 준비했는지다. 켜지면 그림자를 드리우는 물체가 그 맵에도 그려진다.
	bool furBodySun = false;
	// 털 프리셋(칸 1)을 켰는지다. 켜지면 몸통 자기 그림자를 고른 털 컴포넌트의 섹션이 이 프리셋을 읽는다.
	bool furPreset = false;
	std::array<Local, LocalShadowViewMax> locals{};
	std::size_t localCount = 0;
	// 앞 shadowLightCount개만 쓴다. 빈 중괄호를 쓰면 요청을 빈 중괄호로 만들게 되므로 기본 생성자로 둔다(ShadowLight 설명).
	std::array<ShadowLight, RENDER_SHADOW_PRESET_LOCAL_MAX> shadowLights;
	std::size_t shadowLightCount = 0;
};

/** 컴포넌트 하나가 그림자를 보낼 액션이다. 매 프레임 경로라 할당하지 않도록 고정 크기 배열을 쓴다. */
struct ShadowCasterTargets
{
	// 그림자를 보낼 해 그림자 캐스케이드 번호다.
	std::array<std::uint8_t, DirectionalCascadeCount> cascades{};
	std::size_t cascadeCount = 0;
	std::array<std::uint16_t, LocalShadowViewMax> localTiles{};
	std::size_t localCount = 0;
	// 털 몸통 칸 번호다. 일반 메시는 localTiles와 같은 요청을, 털은 피부 겹만 보낸다.
	std::array<std::uint16_t, FurLocalShadowViewMax> furBodyLocalTiles{};
	std::size_t furBodyLocalCount = 0;

	bool Any() const { return cascadeCount > 0 || localCount > 0 || furBodyLocalCount > 0; }
};

namespace
{
	constexpr std::uint8_t PointLightType = 2;
	constexpr std::uint8_t SpotLightType = 3;
	constexpr float DirectionalShadowDistanceCm = 5000.0f;
	// 파티클 시뮬레이션 한 프레임에 지나는 최대 시간(초)이다. 오래 쌓이거나 멈칫한 프레임에 파티클이 크게 튀지 않게 한다.
	constexpr float MaxParticleDeltaSeconds = 0.1f;

	// 파티클 버퍼 이름에 붙이는 다음 번호다. 모든 World가 같은 DataHub를 쓰므로 RenderScene마다 따로 세지 않는다.
	std::uint32_t nextParticleBufferNumber = 0;
	// 털 버퍼 이름에 붙이는 다음 번호다. 해제한 이름은 같은 프레임에 다시 쓸 수 없어 매번 새 번호로 만든다.
	std::uint32_t nextFurBufferNumber = 0;
	// 털 계산 한 번에 지나는 최대 시간(초)이다. FurViewer와 같은 값이다.
	constexpr float MaxFurDeltaSeconds = 1.0f / 30.0f;

	// 털이 섹션을 어떻게 그리는지다. 재질 묶음마다 레이어의 첫 털 섹션에서 정한다.
	enum class FurDrawState
	{
		Undecided,
		// 셸 요청을 보냈다. 묶음의 다른 섹션은 그리지 않는다.
		Shell,
		// 털로 그릴 수 없어 섹션마다 일반 재질로 그린다.
		Fallback
	};

	// 해 그림자 아틀라스는 2 x 2 칸(칸 하나 2048 픽셀)이고 칸 번호가 캐스케이드 번호다.
	constexpr std::uint32_t DirectionalShadowAtlasSize = 4096;
	constexpr std::uint32_t DirectionalShadowAtlasGrid = 2;
	// 캐스케이드 하나가 덮는 깊이를 앞 캐스케이드의 이 배수로 잡는다. 그림자 거리 50 m에서 끝 깊이가 약 3.3, 10, 23.3, 50 m다.
	constexpr float DirectionalCascadeDistributionExponent = 2.0f;
	// 해 그림자 직교 투영의 깊이 범위(cm)다. 조명 시점이 영역 중심에서 빛 반대쪽으로 이 범위의 절반만큼 물러나 그 사이 물체도 그림자를 드리운다.
	constexpr float DirectionalShadowNearClipCm = 1.0f;
	constexpr float DirectionalShadowFarClipCm = 12000.0f;
	// 털 몸통 그림자가 쓰는 해 그림자 영역의 한 변(cm)이다. 캐스케이드와 별개로 그림자 거리 전체를 덮는다.
	constexpr float FurBodyShadowViewSizeCm = 8000.0f;

	// 로컬 그림자 아틀라스는 8 x 8 칸(칸 하나 1024 픽셀)이다. 칸 번호는 왼쪽 위부터 가로로 센다.
	//   0~35  로컬 조명 점광 6개(점광 하나가 번호가 이어지는 6칸)
	//   36~47 로컬 조명 스팟광 12개
	//   48~53 털 몸통 전용 점광 1개, 56~61 털 몸통 전용 스팟광 6개(털 캐릭터를 비추는 조명을 털 없이 한 번 더 그림)
	//   54, 55, 62, 63 해 시점 털 몸통 맵(오른쪽 아래 2 x 2 칸)
	// 해 시점 털 몸통 맵은 해 그림자와 같은 영역을 그리므로 해 그림자와 같은 2048 픽셀이 필요하다.
	constexpr std::uint32_t LocalShadowAtlasSize = 8192;
	constexpr std::uint32_t LocalShadowAtlasGrid = 8;
	constexpr std::uint32_t FurBodyShadowCellX = 6;
	constexpr std::uint32_t FurBodyShadowCellY = 6;
	constexpr std::uint32_t FurBodyShadowCellCount = 2; // 한 변의 칸 수

	// 털 몸통 자기 그림자는 레이어 0의 위 구역과 그림자 프리셋 칸 1을 쓴다. 그리기 액션은 구역 왼쪽 위 칸의 번호를 쓴다.
	// 해 그림자처럼 레이어 0에만 둔다. 0U를 넘기면 SendRTB가 액션 ID를 받는 형태로 골라지므로 레이어 타입 상수로 넘긴다.
	constexpr std::uint8_t FurBodyShadowLayer = 0;
	constexpr std::uint16_t FurBodyShadowTile = FurBodyShadowCellY * LocalShadowAtlasGrid + FurBodyShadowCellX;
	constexpr std::uint16_t FurBodyShadowPresetSlot = 1;

	// 로컬 그림자를 받는 기본 프리셋 칸이다. 대부분의 객체 데이터가 shadowPreset 0을 쓴다.
	constexpr std::uint16_t LocalShadowPresetSlot = 0;
	// 로컬 조명 그림자 투영의 near 거리(cm)다.
	constexpr float LocalShadowNearCm = 10.0f;
	// 스팟광 원뿔 가장자리가 잘리지 않게 더하는 시야각(도)과 시야각 상한(도)이다.
	constexpr float SpotShadowFovMarginDegrees = 2.0f;
	constexpr float SpotShadowMaxFovDegrees = 170.0f;
	// 점광 면 경계에서 칸 밖을 읽지 않게 90도에 더하는 시야각(도)이다.
	constexpr float PointShadowFovMarginDegrees = 2.0f;
	// 렌더러(SetShadowLocal)의 점광 면 순서다. 물체가 어느 면에 닿는지 판정할 때 쓴다.
	const std::array<Vector3, PointShadowFaceCount> PointShadowFaceDirections = { {
		{ 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }
	} };

	/** eye에서 forward 방향을 보는 조명 뷰 행렬이다. forward는 단위 벡터여야 한다. 수직에 가까우면 기준 축을 바꿔 외적이 0에 가까워지지 않게 한다. */
	Matrix4x4 CreateLightViewMatrix(const Vector3& eye, const Vector3& forward)
	{
		const Vector3 referenceUp = std::abs(forward.y) < 0.99f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 0.0f, 0.0f, 1.0f };
		const Vector3 right = referenceUp.Cross(forward);
		const Vector3 lightRight = right / std::sqrt(right.Dot(right));
		const Vector3 lightUp = forward.Cross(lightRight);

		// 월드 위치와 조명 카메라의 차이를 각 조명 축에 투영한다.
		return Matrix4x4{ {
			{ lightRight.x, lightUp.x, forward.x, 0.0f },
			{ lightRight.y, lightUp.y, forward.y, 0.0f },
			{ lightRight.z, lightUp.z, forward.z, 0.0f },
			{ -eye.Dot(lightRight), -eye.Dot(lightUp), -eye.Dot(forward), 1.0f }
		} };
	}

	/** center를 중심으로 한 변 viewSize(cm)의 영역에 lightForward 방향 해 그림자를 그리는 직교 조명 행렬이다. lightForward는 단위 벡터여야 한다. */
	Matrix4x4 CreateDirectionalLightViewProjection(const Vector3& center, const Vector3& lightForward, float viewSize)
	{
		const Vector3 lightEye = center - lightForward * std::midpoint(DirectionalShadowNearClipCm, DirectionalShadowFarClipCm);
		return CreateLightViewMatrix(lightEye, lightForward) * Matrix4x4::CreateOrthographicViewSize(viewSize, viewSize, DirectionalShadowNearClipCm, DirectionalShadowFarClipCm);
	}

	/** 카메라 시야 중 카메라 깊이 구간을 감싸는 구다. 중심은 카메라 앞쪽 축 위에 있다. */
	struct CascadeSphere
	{
		// 카메라 위치에서 앞쪽 축을 따라 잰 중심 깊이(cm)다.
		float centerDepth = 0.0f;
		float radius = 0.0f;
	};

	/**
	 * camera 시야에서 깊이 nearDepth부터 farDepth(cm)까지의 구간을 감싸는 가장 작은 구를 계산한다.
	 * 반지름은 카메라 회전과 상관없으므로 이 구로 맞춘 그림자 영역은 카메라를 돌려도 크기가 바뀌지 않는다.
	 */
	CascadeSphere CalculateCascadeSphere(const CameraViewInfo& camera, float aspectRatio, float nearDepth, float farDepth)
	{
		if (camera.projectionMode == CameraProjectionMode::Orthographic)
		{
			// 직교 시야는 어느 깊이에서나 단면이 같으므로 구간 가운데가 중심이다.
			const float halfHeight = camera.orthographicHeight * 0.5f;
			const float halfWidth = halfHeight * aspectRatio;
			const float halfDepth = (farDepth - nearDepth) * 0.5f;
			return { nearDepth + halfDepth, std::sqrt(halfDepth * halfDepth + halfWidth * halfWidth + halfHeight * halfHeight) };
		}

		// 깊이 d의 단면 모서리는 앞쪽 축에서 d * k만큼 떨어져 있다.
		const float tanHalfY = std::tan(Math::DegreesToRadians(camera.verticalFovDegrees) * 0.5f);
		const float tanHalfX = tanHalfY * aspectRatio;
		const float kSquared = tanHalfX * tanHalfX + tanHalfY * tanHalfY;
		// 가까운 모서리와 먼 모서리까지 거리가 같은 축 위의 점이다. 그 점이 구간 끝을 넘으면 먼 단면의 중심이 가장 작은 구의 중심이다.
		const float centerDepth = (std::min)((nearDepth + farDepth) * (1.0f + kSquared) * 0.5f, farDepth);
		const float toFar = farDepth - centerDepth;
		return { centerDepth, std::sqrt(toFar * toFar + farDepth * farDepth * kSquared) };
	}

	/** request의 그림자 요청을 targets의 모든 액션(털 몸통 칸 포함)에 보낸다. 털이 아닌 메시가 쓴다. */
	void SendShadowRequest(const Hakko::DataHub::RTB_DrawSDW& request, const ShadowCasterTargets& targets, std::uint8_t layer)
	{
		Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[layer];
		for (std::size_t index = 0; index < targets.cascadeCount; ++index)
		{
			Hakko::DataHub::SendRTB(request, target.actionGlobalSDWs[targets.cascades[index]]);
		}
		for (std::size_t index = 0; index < targets.localCount; ++index)
		{
			Hakko::DataHub::SendRTB(request, target.actionLocalSDWs[targets.localTiles[index]]);
		}
		for (std::size_t index = 0; index < targets.furBodyLocalCount; ++index)
		{
			Hakko::DataHub::SendRTB(request, target.actionLocalSDWs[targets.furBodyLocalTiles[index]]);
		}
	}

	/** fur가 바닥에는 털 모양을 드리우고 자기에게는 몸통 그림자만 받는 설정인지다. */
	bool UsesFurBodySelfShadow(const FurMaterialParameters& fur)
	{
		return fur.shadowCast == FurShadowCast::Full && fur.selfShadow == FurSelfShadow::Body;
	}

	/** id가 0이면 value를 새로 넣어 id를 받고, 아니면 내용만 바꾼다. 실패하면 false다. */
	template <typename CustomDataBox>
	bool StoreCustomDataBox(Hakko::DataHub::DataBoxID& id, const CustomDataBox& value)
	{
		if (id == 0)
		{
			// 256바이트 맞춤 타입은 값으로 넘길 수 없어 참조로 받고, AddDataBox에는 복사본을 넘긴다.
			id = Hakko::DataHub::DataBoxCustomizer::AddDataBox<CustomDataBox>(CustomDataBox(value));
			return id != 0;
		}
		return Hakko::DataHub::DataBoxCustomizer::UpdateDataBox<CustomDataBox>(id, value);
	}

	void ClearDrawRequests(std::uint8_t layer)
	{
		Hakko::DataHub::ClearOpaqueDrawRequests(layer);
		Hakko::DataHub::ClearTranslucentDrawRequests(layer);
		Hakko::DataHub::ClearShadowDrawRequests(layer);
		Hakko::DataHub::ClearDebugDrawRequests(layer);
		Hakko::DataHub::ClearDebugMaskDrawRequests(layer);
	}

	// 외곽선을 두를 컴포넌트와 그 색 데이터 ID다. 컴포넌트 키는 비소유이며 역참조하지 않는다.
	using MeshOutlineColorIds = std::unordered_map<const StaticMeshComponent*, Hakko::DataHub::DataBoxID>;

	/** component가 colorIds에 있으면 방금 제출한 request와 같은 메시와 객체 데이터로 외곽선 마스크 요청을 보낸다. */
	template <typename DrawRequest>
	void SendMeshOutline(const DrawRequest& request, bool isSkinned, const StaticMeshComponent* component, const MeshOutlineColorIds& colorIds, std::uint8_t layer)
	{
		const auto found = colorIds.find(component);
		if (found == colorIds.end()) { return; }

		// 직접 만든 그리기 설정에는 짝이 되는 채우기 설정이 없어서 정점 종류에 맞는 기본 채우기 설정을 넘긴다.
		const Hakko::DataHub::DrawPropID fillDrawPropID = isSkinned ? RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_ID : RESERVED_DRAWPROP_DEBUG_FILL_ID;
		Hakko::DataHub::SendRTB(Hakko::DataHub::MakeDebugMaskRequest(request, found->second, fillDrawPropID), layer);
	}

	float LightBrightness(const Hakko::DataHub::DataBox_RenderLight& light)
	{
		const float luminance = light.color.x * 0.2126f + light.color.y * 0.7152f + light.color.z * 0.0722f;
		return std::isfinite(luminance) ? (std::max)(luminance, 0.0f) : 0.0f;
	}

	/** position(카메라나 털 캐릭터)에서 본 조명의 중요도다. 밝기에 범위 / max(범위, 거리)를 곱해 밝고 가까운 조명이 앞에 온다. */
	float ScoreLightAt(const Hakko::DataHub::DataBox_RenderLight& light, const Vector3& position)
	{
		const Vector3 offset = Vector3{ light.position.x, light.position.y, light.position.z } - position;
		const float distance = std::sqrt(offset.Dot(offset));
		const float coverage = std::isfinite(distance) ? light.range / (std::max)(light.range, distance) : 0.0f;
		return LightBrightness(light) * coverage;
	}

	void SelectLocalLightsForView(std::vector<RenderSceneLocalLight>& lights, const CameraViewInfo& camera, const Matrix4x4& view, float aspectRatio)
	{
		constexpr std::size_t maxLights = RENDER_LIGHT_MAX - 1;
		if (lights.size() <= maxLights) { return; }

		struct RankedLight
		{
			std::size_t index;
			bool touchesView;
			float score;
		};

		const bool isPerspective = camera.projectionMode == CameraProjectionMode::Perspective;
		const float halfHeight = isPerspective ? std::tan(Math::DegreesToRadians(camera.verticalFovDegrees * 0.5f)) : camera.orthographicHeight * 0.5f;
		const float halfWidth = halfHeight * aspectRatio;
		const float sideScaleX = isPerspective ? std::hypot(1.0f, halfWidth) : 1.0f;
		const float sideScaleY = isPerspective ? std::hypot(1.0f, halfHeight) : 1.0f;
		std::vector<RankedLight> ranked;
		ranked.reserve(lights.size());

		for (std::size_t index = 0; index < lights.size(); ++index)
		{
			const Hakko::DataHub::DataBox_RenderLight& light = lights[index].data;
			const Vector3 position{ light.position.x, light.position.y, light.position.z };
			const float viewX = position.x * view.m[0][0] + position.y * view.m[1][0] + position.z * view.m[2][0] + view.m[3][0];
			const float viewY = position.x * view.m[0][1] + position.y * view.m[1][1] + position.z * view.m[2][1] + view.m[3][1];
			const float viewZ = position.x * view.m[0][2] + position.y * view.m[1][2] + position.z * view.m[2][2] + view.m[3][2];
			const float extent = isPerspective ? viewZ : 1.0f;
			// 범위 구가 여섯 시야 평면 중 하나의 바깥에 완전히 있을 때만 시야 밖으로 본다.
			const bool touchesDepth = viewZ + light.range >= camera.nearClipDistance && viewZ - light.range <= camera.farClipDistance;
			const bool touchesX = std::abs(viewX) - halfWidth * extent <= light.range * sideScaleX;
			const bool touchesY = std::abs(viewY) - halfHeight * extent <= light.range * sideScaleY;
			ranked.push_back({ index, touchesDepth && touchesX && touchesY, ScoreLightAt(light, camera.position) });
		}

		std::partial_sort(ranked.begin(), ranked.begin() + maxLights, ranked.end(), [](const RankedLight& lhs, const RankedLight& rhs)
		{
			if (lhs.touchesView != rhs.touchesView) { return lhs.touchesView; }
			if (lhs.score != rhs.score) { return lhs.score > rhs.score; }
			return lhs.index < rhs.index;
		});

		std::vector<RenderSceneLocalLight> selected;
		selected.reserve(maxLights);
		for (std::size_t index = 0; index < maxLights; ++index)
		{
			selected.push_back(lights[ranked[index].index]);
		}
		lights.swap(selected);
	}

	/** 조명 범위의 최솟값(cm)을 적용한 값이다. 0 범위로 나누지 않게 한다. 거리 검사와 조명 격자가 같은 값을 써야 후보가 빠지지 않는다. */
	float LightTestRange(const Hakko::DataHub::DataBox_RenderLight& light)
	{
		return (std::max)(light.range, 1e-4f);
	}

	/** 중심 center, 반 크기 extents인 경계 상자에서 조명까지 가장 가까운 거리의 제곱이다. */
	float NearestDistanceSquared(const Hakko::DataHub::DataBox_RenderLight& light, const Vector3& center, const Vector3& extents)
	{
		const float dx = (std::max)(std::abs(center.x - light.position.x) - extents.x, 0.0f);
		const float dy = (std::max)(std::abs(center.y - light.position.y) - extents.y, 0.0f);
		const float dz = (std::max)(std::abs(center.z - light.position.z) - extents.z, 0.0f);
		return dx * dx + dy * dy + dz * dz;
	}

	/** 중심 center, 반 크기 extents인 경계 상자에 조명이 주는 대략의 기여도다. 범위 밖이면 0이다. */
	float EstimateLightContribution(const Hakko::DataHub::DataBox_RenderLight& light, const Vector3& center, const Vector3& extents)
	{
		const Vector3 centerOffset{ center.x - light.position.x, center.y - light.position.y, center.z - light.position.z };

		// sqrt(d) / r < 1과 d < r * r는 같은 조건이라 제곱끼리 비교한다. 호출자가 먼저 걸러도 계약을 지키려고 남긴다.
		const float range = LightTestRange(light);
		const float distanceSquared = NearestDistanceSquared(light, center, extents);
		if (!(distanceSquared < range * range)) { return 0.0f; }

		const float ratio = std::sqrt(distanceSquared) / range;
		// 경계에서 반올림으로 1이 될 수 있어 기존 검사를 남긴다. 1 - ratio * ratio가 음수면 powf가 NaN이 된다.
		if (!(ratio < 1.0f)) { return 0.0f; }

		// RenderScene은 셰이더 기본 범위 창 감쇠를 사용한다.
		float attenuation = std::pow(1.0f - ratio * ratio, light.falloff);
		if (light.type == SpotLightType)
		{
			const float centerDistance = std::sqrt(centerOffset.Dot(centerOffset));
			const float radius = std::sqrt(extents.Dot(extents));
			// 경계 상자를 감싼 구에서 얻을 수 있는 최대 각도 감쇠로 추정한다.
			if (centerDistance > radius)
			{
				const Vector3 direction{ light.direction.x, light.direction.y, light.direction.z };
				const float centerCos = std::clamp(direction.Dot(centerOffset / centerDistance), -1.0f, 1.0f);
				const float closestAngle = (std::max)(0.0f, std::acos(centerCos) - std::asin(radius / centerDistance));
				const float cosOuter = std::cos(light.spotAngle * 0.5f);
				const float cosInner = light.spotInnerAngle > 0.0f ? std::cos((std::min)(light.spotInnerAngle, light.spotAngle) * 0.5f) : cosOuter + 0.05f;
				const float angularWeight = std::clamp((std::cos(closestAngle) - cosOuter) / (std::max)(cosInner - cosOuter, 1e-4f), 0.0f, 1.0f);
				attenuation *= angularWeight * angularWeight * (3.0f - 2.0f * angularWeight);
			}
		}

		return LightBrightness(light) * attenuation;
	}

	// 조명 번호를 격자의 64비트 묶음에 담으므로 한 레이어의 조명 수가 그보다 많으면 안 된다.
	static_assert(RENDER_LIGHT_MAX - 1 <= LocalLightGrid::MaxLights, "Local lights must fit in the light grid bit mask");

	void FillAffectLights(const RenderSceneLayerLightData& layerLights, const AABB& bounds, std::uint32_t (&slots)[8])
	{
		struct RankedLight
		{
			std::uint32_t slot;
			float score;
		};

		std::array<RankedLight, RENDER_LIGHT_MAX - 1> ranked{};
		std::size_t count = 0;
		// 조명마다 같은 값이라 물체마다 한 번만 계산한다.
		const Vector3 center = bounds.GetCenter();
		const Vector3 extents = bounds.GetExtents();
		// 격자가 고른 후보를 작은 번호부터 꺼내므로 모든 조명을 차례로 볼 때와 같은 순서로 점수를 매긴다.
		const std::vector<RenderSceneLocalLight>& lights = layerLights.lights;
		for (std::uint64_t candidates = layerLights.grid.FindCandidates(bounds); candidates != 0; candidates &= candidates - 1)
		{
			const std::size_t index = static_cast<std::size_t>(std::countr_zero(candidates));
			// 격자는 lights와 함께 다시 만들어 번호가 항상 목록 안이지만, 어긋나도 목록 밖을 읽지 않게 멈춘다.
			if (index >= lights.size()) { break; }

			const Hakko::DataHub::DataBox_RenderLight& light = lights[index].data;
			// 격자 후보는 칸 단위라 넉넉하다. 범위 밖 조명이 대부분이다. 비싼 기여도 함수는 입구에서 레지스터를 많이 저장하므로 부르기 전에 거리 제곱으로 거른다.
			const float range = LightTestRange(light);
			if (!(NearestDistanceSquared(light, center, extents) < range * range)) { continue; }

			const float score = EstimateLightContribution(light, center, extents);
			if (score > 0.0f)
			{
				ranked[count++] = { static_cast<std::uint32_t>(index + 1), score };
			}
		}

		const std::size_t selected = (std::min)(count, std::size(slots));
		std::partial_sort(ranked.begin(), ranked.begin() + selected, ranked.begin() + count, [](const RankedLight& lhs, const RankedLight& rhs)
		{
			if (lhs.score == rhs.score) { return lhs.slot < rhs.slot; }
			return lhs.score > rhs.score;
		});

		// 호출자가 0으로 초기화한 슬롯 배열에 영향을 주는 조명만 기록한다.
		for (std::size_t index = 0; index < selected; ++index)
		{
			slots[index] = ranked[index].slot;
		}
	}

	std::uint16_t CalculateTranslucentDepth(
		const Vector3& localCenter, const Matrix4x4& worldMatrix, const Matrix4x4& viewMatrix,
		float nearClipDistance, float farClipDistance)
	{
		// 행 벡터를 월드, 카메라 순으로 변환하고 정렬에 필요한 Z만 구한다.
		const Matrix4x4 worldView = worldMatrix * viewMatrix;
		const float viewZ = localCenter.x * worldView.m[0][2] + localCenter.y * worldView.m[1][2]
			+ localCenter.z * worldView.m[2][2] + worldView.m[3][2];
		const float normalizedDepth = (viewZ - nearClipDistance) / (farClipDistance - nearClipDistance);
		if (std::isnan(normalizedDepth)) { return 0; }

		// Hakko는 값이 큰 투명 요청부터 그린다.
		constexpr auto maxDepth = (std::numeric_limits<std::uint16_t>::max)();
		return static_cast<std::uint16_t>(std::clamp(normalizedDepth, 0.0f, 1.0f) * maxDepth);
	}

	/** 셰이더(HLSL)가 행렬을 열 단위로 읽으므로 전치하고, 렌더러가 받는 행렬 타입으로 옮긴다. */
	DirectX::XMMATRIX ToShaderMatrix(const Matrix4x4& matrix)
	{
		DirectX::XMFLOAT4X4 values;
		for (int row = 0; row < 4; ++row)
		{
			for (int col = 0; col < 4; ++col)
			{
				values.m[row][col] = matrix.m[col][row];
			}
		}

		return DirectX::XMLoadFloat4x4(&values);
	}

	/** 모든 뼈를 단위 행렬로 채운 뼈 행렬 묶음을 만든다. 뼈 자세를 계산하기 전에 메시를 원래 모양으로 그릴 때 쓴다. */
	Hakko::DataHub::DataBox_Render3DOptional CreateIdentityBoneData()
	{
		Hakko::DataHub::DataBox_Render3DOptional boneData{};
		for (DirectX::XMMATRIX& boneTransform : boneData.boneTransforms)
		{
			boneTransform = DirectX::XMMatrixIdentity();
		}
		return boneData;
	}

	/** 뼈 행렬 결과를 같이 쓸 수 있는 연결의 키다. 모델, 스킨 번호, 포즈, 메시 노드 역행렬이 같으면 뼈 행렬도 같다. */
	struct SharedBoneKey
	{
		const Model* model = nullptr;
		std::size_t skinIndex = 0;
		// nullptr면 모델 배치표의 원래 값을 포즈로 쓴다.
		const AnimationComponent* pose = nullptr;
		// 값을 비트 그대로 비교한다. 같은 부모와 같은 값에서 나온 행렬만 같다고 본다.
		Matrix4x4 meshModelInverse;

		bool operator==(const SharedBoneKey& other) const
		{
			return model == other.model && skinIndex == other.skinIndex && pose == other.pose
				&& std::memcmp(meshModelInverse.m, other.meshModelInverse.m, sizeof(meshModelInverse.m)) == 0;
		}
	};

	struct SharedBoneKeyHash
	{
		std::size_t operator()(const SharedBoneKey& key) const
		{
			std::size_t hash = std::hash<const void*>{}(key.model);
			const auto combine = [&hash](std::size_t value) { hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2); };
			combine(key.skinIndex);
			combine(std::hash<const void*>{}(key.pose));
			combine(std::hash<std::string_view>{}(std::string_view(reinterpret_cast<const char*>(key.meshModelInverse.m), sizeof(key.meshModelInverse.m))));
			return hash;
		}
	};

	/** 한 번의 PrepareDrawRequests에서 SharedBoneKey마다 구한 포즈다. 같은 키의 연결은 행렬을 다시 계산하지 않고 먼저 올린 DataBox를 같이 쓴다. */
	struct SharedBonePose
	{
		// joints 순서의 뼈 행렬이다. isCalculated가 false면 비어 있고 원래 모양(단위 행렬)으로 그린다.
		std::vector<Matrix4x4> matrices;
		bool isCalculated = false;
		// 이 포즈를 올린 뼈 DataBox다. 이 키의 연결을 아직 하나도 그리지 않았으면 0이다.
		Hakko::DataHub::DataBoxID dataId = 0;
	};

	/** 원본 큐브의 구운 환경을 Hakko에 준비해 outIBL의 반사와 확산 ID를 채운다. 구운 환경이 없거나 준비에 실패하면 outIBL을 바꾸지 않고 false다. */
	bool PrepareBakedIBL(const TextureCube& cubemap, Hakko::DataHub::Layer_IBL& outIBL)
	{
		// 처음 요청한 원본은 여기서 구운 파일을 읽는다. 이후에는 캐시 조회만 한다.
		const std::shared_ptr<const BakedEnvironment> baked = AssetManager::Get().LoadBakedEnvironment(cubemap);
		if (baked == nullptr) { return false; }

		Hakko::DataHub::TexID specularID = 0;
		Hakko::DataHub::TexID diffuseID = 0;
		if (!HakkoResources::PrepareBakedEnvironment(*baked, specularID, diffuseID)) { return false; }

		outIBL.specularTexId = specularID;
		outIBL.diffuseTexId = diffuseID;
		return true;
	}

	/** 컴포넌트가 붙은 GameObject의 월드 전방을 수평면에 눕힌 +Y축 회전 각도(라디안)다. */
	float GetWorldYawRadians(const Component& component)
	{
		const GameObject* owner = component.GetGameObject();
		if (owner == nullptr) { return 0.0f; }
		const TransformComponent& transform = owner->GetTransformComponent();

		// 전방이 정확히 위나 아래를 향하면 atan2(0, 0)이 0을 돌려준다.
		const Vector3 forward = transform.GetForwardVector();
		return std::atan2(forward.x, forward.z);
	}
}

void RenderScene::AddStaticMeshComponent(StaticMeshComponent* component)
{
	if (component == nullptr) { return; }
	if (std::ranges::find(meshRecords, component, &MeshRenderRecord::component) != meshRecords.end()) { return; }

	meshRecords.push_back({ .component = component });
}

void RenderScene::RemoveStaticMeshComponent(StaticMeshComponent* component)
{
	const auto found = std::ranges::find(meshRecords, component, &MeshRenderRecord::component);
	if (found == meshRecords.end()) { return; }

	ReleaseMeshRecord(*found);
	// 그리는 순서가 의미를 가질 수 있으므로 마지막 원소와 바꾸지 않고 순서를 유지해 지운다.
	meshRecords.erase(found);
}

void RenderScene::ReleaseMeshRecord(MeshRenderRecord& record)
{
	for (std::vector<Hakko::DataHub::DataBoxID>& objectDataIds : record.objectDataIdsByLayer)
	{
		for (const Hakko::DataHub::DataBoxID dataId : objectDataIds)
		{
			// ID를 받은 적 없는 칸이다.
			if (dataId == 0) { continue; }
			Hakko::DataHub::RemoveDataBox(Hakko::DataHub::DataBoxType_DtB_3DGeneral, dataId);
		}
		objectDataIds.clear();
	}

	if (record.boneDataId != 0)
	{
		Hakko::DataHub::RemoveDataBox(Hakko::DataHub::DataBoxType_DtB_3DOptional, record.boneDataId);
		record.boneDataId = 0;
	}

	// 0이면 아무것도 하지 않는다.
	for (const Hakko::DataHub::DataBoxID id : record.toonParamsIds) { Hakko::DataHub::DataBoxCustomizer::RemoveDataBox<DtB_Fur>(id); }
	record.toonParamsIds.clear();

	ReleaseFurBufferEntries(record.furEntries);
	record.furEntries.clear();
}

void RenderScene::AddLightComponent(LightComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(lightComponents.begin(), lightComponents.end(), component) != lightComponents.end()) { return; }

	lightComponents.push_back(component);
}

void RenderScene::RemoveLightComponent(LightComponent* component)
{
	const auto found = std::find(lightComponents.begin(), lightComponents.end(), component);
	if (found == lightComponents.end()) { return; }

	lightComponents.erase(found);
}

void RenderScene::AddSkyboxComponent(SkyboxComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(skyboxComponents.begin(), skyboxComponents.end(), component) != skyboxComponents.end()) { return; }

	skyboxComponents.push_back(component);
}

void RenderScene::RemoveSkyboxComponent(SkyboxComponent* component)
{
	std::erase(skyboxComponents, component);
}

void RenderScene::AddSkyLightComponent(SkyLightComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(skyLightComponents.begin(), skyLightComponents.end(), component) != skyLightComponents.end()) { return; }

	skyLightComponents.push_back(component);
}

void RenderScene::RemoveSkyLightComponent(SkyLightComponent* component)
{
	std::erase(skyLightComponents, component);
}

void RenderScene::AddReflectionCaptureComponent(ReflectionCaptureComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(reflectionCaptureComponents.begin(), reflectionCaptureComponents.end(), component) != reflectionCaptureComponents.end()) { return; }

	reflectionCaptureComponents.push_back(component);
}

void RenderScene::RemoveReflectionCaptureComponent(ReflectionCaptureComponent* component)
{
	std::erase(reflectionCaptureComponents, component);
}

void RenderScene::AddExponentialHeightFogComponent(ExponentialHeightFogComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(exponentialHeightFogComponents.begin(), exponentialHeightFogComponents.end(), component) != exponentialHeightFogComponents.end()) { return; }

	exponentialHeightFogComponents.push_back(component);
}

void RenderScene::RemoveExponentialHeightFogComponent(ExponentialHeightFogComponent* component)
{
	std::erase(exponentialHeightFogComponents, component);
}

void RenderScene::AddParticleSystemComponent(ParticleSystemComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(particleSystemComponents.begin(), particleSystemComponents.end(), component) != particleSystemComponents.end()) { return; }

	particleSystemComponents.push_back(component);
}

void RenderScene::RemoveParticleSystemComponent(ParticleSystemComponent* component)
{
	const auto found = particleBuffers.find(component);
	if (found != particleBuffers.end())
	{
		ReleaseParticleEntry(found->second);
		particleBuffers.erase(found);
	}

	std::erase(particleSystemComponents, component);
}

void RenderScene::PrepareParticleBuffers()
{
	for (const ParticleSystemComponent* component : particleSystemComponents)
	{
		const auto found = particleBuffers.find(component);

		if (!component->IsOwnerActive() || !IsAssetUsable(component->GetEffect()))
		{
			// 꺼진 객체나 에셋이 없는 방출기의 파티클은 바로 사라지고, 다시 켜거나 에셋을 지정하면 빈 버퍼에서 새로 시작한다.
			if (found != particleBuffers.end())
			{
				ReleaseParticleEntry(found->second);
				particleBuffers.erase(found);
			}
			continue;
		}

		const ParticleSettings& settings = component->GetEffect()->settings;
		const bool isPulse = settings.emitMode == ParticleEmitMode::Pulse;
		// Pulse는 입자 하나라 maxParticles를 보지 않는다.
		const int requestedCount = isPulse ? 1 : settings.maxParticles;
		if (found != particleBuffers.end() && !found->second.needsRebuild && found->second.requestedCount == requestedCount && found->second.emitMode == settings.emitMode) { continue; }

		// 크기, 방출 방식이 바뀌었거나 다시 시작을 요청했으면 이전 버퍼를 먼저 해제한다.
		if (found != particleBuffers.end()) { ReleaseParticleEntry(found->second); }

		ParticleBufferEntry entry;
		entry.requestedCount = requestedCount;
		entry.emitMode = settings.emitMode;
		entry.secondsUntilNextBurst = PickBurstInterval(settings);

		const std::wstring bufferName = L"ParticleSystem_" + std::to_wstring(nextParticleBufferNumber++);
		if (isPulse)
		{
			entry.buffers = ParticleRendering::CreatePulseBuffer(bufferName);
			particleBuffers.insert_or_assign(component, std::move(entry));
			continue;
		}
		// Burst만 번호표와 출생 표 버퍼가 있다. 이름이 비어 있으면 만들지 않는다.
		const bool isBurst = settings.emitMode == ParticleEmitMode::Burst;
		const std::wstring counterName = isBurst ? L"ParticleCounter_" + std::to_wstring(nextParticleBufferNumber++) : std::wstring();
		const std::wstring birthName = isBurst ? L"ParticleBirth_" + std::to_wstring(nextParticleBufferNumber++) : std::wstring();
		entry.buffers = ParticleRendering::CreateBuffers(bufferName, counterName, birthName, requestedCount);

		particleBuffers.insert_or_assign(component, std::move(entry));
	}
}

void RenderScene::ReleaseParticleEntry(const ParticleBufferEntry& entry)
{
	ParticleRendering::ReleaseBuffers(entry.buffers);
	if (entry.simId != 0) { Hakko::DataHub::DataBoxCustomizer::RemoveDataBox<DtB_ParticleSim>(entry.simId); }
}

void RenderScene::AdvanceParticleTime(float deltaSeconds)
{
	// 0, 음수 및 NaN은 시간을 흘리지 않는다.
	if (!(deltaSeconds > 0.0f)) { return; }

	// 보여 주지 않는 동안 쌓여도 한 번에 진행하는 시간은 최대값을 넘지 않는다.
	pendingParticleSeconds = (std::min)(pendingParticleSeconds + deltaSeconds, MaxParticleDeltaSeconds);
	totalParticleSeconds += deltaSeconds;
}

void RenderScene::UpdateParticleBursts(float deltaSeconds)
{
	// 시간이 흐르지 않은 레이어(같은 프레임의 다음 레이어, 일시정지)는 상태를 그대로 둔다.
	if (!(deltaSeconds > 0.0f)) { return; }

	for (ParticleSystemComponent* component : particleSystemComponents)
	{
		const auto found = particleBuffers.find(component);
		if (found == particleBuffers.end() || found->second.buffers.bufferCount == 0) { continue; }

		ParticleBufferEntry& entry = found->second;
		const ParticleSettings& settings = component->GetEffect()->settings;
		entry.burstCountThisFrame = 0;
		entry.burstBrightnessThisFrame = 1.0f;
		if (entry.secondsSinceLastBurst.has_value()) { *entry.secondsSinceLastBurst += deltaSeconds; }
		entry.secondsSinceActive = component->IsActive() ? 0.0f : entry.secondsSinceActive + deltaSeconds;

		// 연결 방출기는 소스의 결과가 정해진 뒤 아래에서 따로 진행한다.
		if (settings.emitMode != ParticleEmitMode::Burst || !component->IsActive()) { continue; }
		if (!ParticleRendering::HasBurstBuffers(entry.buffers) || settings.linkedBurstCount > 0) { continue; }

		// Once는 활성이 된 뒤 처음 갱신에서 바로 터지고 비활성이 된다. 다시 재생하려면 Activate를 부른다.
		const bool once = settings.loopBehavior == ParticleLoopBehavior::Once;
		if (once) { component->Deactivate(); }
		else
		{
			entry.secondsUntilNextBurst -= deltaSeconds;
			if (entry.secondsUntilNextBurst > 0.0f) { continue; }
		}

		// 한 프레임에 간격이 여러 번 지나도 한 번만 내보낸다.
		entry.burstCountThisFrame = PickBurstCount(settings, 0);
		entry.secondsSinceLastBurst = 0.0f;
		entry.lastBurstStrong = settings.strongBurstCount > 0 && entry.burstCountThisFrame >= settings.strongBurstCount;
		component->PlayBurstAudio();
		entry.secondsUntilNextBurst = PickBurstInterval(settings);
	}

	// 독립 방출기의 결과를 먼저 계산해 객체 등록 순서와 관계없이 같은 프레임에 이어서 방출한다.
	for (ParticleSystemComponent* component : particleSystemComponents)
	{
		const auto found = particleBuffers.find(component);
		if (found == particleBuffers.end() || !ParticleRendering::HasBurstBuffers(found->second.buffers) || !component->IsActive()) { continue; }
		const ParticleSettings& settings = component->GetEffect()->settings;
		if (settings.emitMode != ParticleEmitMode::Burst || settings.linkedBurstCount == 0) { continue; }

		ParticleBufferEntry& entry = found->second;
		const ParticleBufferEntry* source = FindParticleBurstSource(*component);
		const bool sourceFired = source != nullptr && source->burstCountThisFrame > 0;
		// Once 연결 방출기는 자기 간격으로 터지지 않고, 다음 재생에도 따라 터지도록 활성으로 남는다.
		if (settings.loopBehavior == ParticleLoopBehavior::Once)
		{
			if (!sourceFired) { continue; }
		}
		else
		{
			entry.secondsUntilNextBurst -= deltaSeconds;
			if (!sourceFired && entry.secondsUntilNextBurst > 0.0f) { continue; }
		}

		// 소스가 터지면 연결 개수를, 자체 간격이 지났으면 개수 범위를 쓴다.
		int countOverride = 0;
		if (sourceFired)
		{
			countOverride = source->lastBurstStrong && settings.linkedStrongBurstCount > 0
				? settings.linkedStrongBurstCount : settings.linkedBurstCount;
		}
		entry.burstCountThisFrame = PickBurstCount(settings, countOverride);
		entry.secondsSinceLastBurst = 0.0f;
		entry.lastBurstStrong = sourceFired && source->lastBurstStrong;
		// 자체 간격으로 터진 Burst는 평소 밝기다.
		entry.burstBrightnessThisFrame = sourceFired ? settings.linkedBurstBrightness : 1.0f;
		component->PlayBurstAudio();
		entry.secondsUntilNextBurst = PickBurstInterval(settings);
	}
}

bool RenderScene::IsParticleSystemIdle(const ParticleSystemComponent& component, const ParticleSettings& settings, const ParticleBufferEntry& entry)
{
	if (component.IsActive() || entry.burstCountThisFrame > 0) { return false; }
	if (settings.emitMode == ParticleEmitMode::Burst)
	{
		// 출생 지연만큼 수명이 늘어난 채 태어나므로(particleBurst_CS) 물결 간격과 퍼짐의 상한을 더한다. 터진 적이 없으면 버퍼가 비어 있다.
		if (!entry.secondsSinceLastBurst.has_value()) { return true; }
		const float waves = static_cast<float>((std::max)(settings.burstWaveCount - 1, 0));
		const float settleSeconds = settings.lifeMax + waves * settings.burstWaveIntervalMax + settings.burstWaveSpread;
		return *entry.secondsSinceLastBurst > settleSeconds;
	}
	if (settings.emitMode == ParticleEmitMode::Continuous) { return entry.secondsSinceActive > settings.lifeMax; }
	return false;
}

const RenderScene::ParticleBufferEntry* RenderScene::FindParticleBurstSource(const ParticleSystemComponent& component) const
{
	const ParticleSystemComponent* source = component.GetBurstSource();
	if (source == nullptr || source == &component) { return nullptr; }
	const GameObject* owner = source->GetGameObject();
	if (owner == nullptr || owner->IsPendingDestroy() || &owner->GetWorld() != &component.GetGameObject()->GetWorld()) { return nullptr; }
	// 버퍼가 있으면 에셋이 쓸 수 있는 상태다(PrepareParticleBuffers가 보장한다).
	const auto found = particleBuffers.find(source);
	if (found == particleBuffers.end() || !ParticleRendering::HasBurstBuffers(found->second.buffers)) { return nullptr; }
	const ParticleSettings& settings = source->GetEffect()->settings;
	if (settings.emitMode != ParticleEmitMode::Burst || settings.linkedBurstCount > 0) { return nullptr; }
	return &found->second;
}

int RenderScene::PickBurstCount(const ParticleSettings& settings, int countOverride)
{
	if (countOverride > 0) { return countOverride; }
	if (settings.burstCountMin >= settings.burstCountMax) { return settings.burstCountMin; }
	std::uniform_int_distribution<int> count(settings.burstCountMin, settings.burstCountMax);
	return count(burstRandom);
}

float RenderScene::PickBurstInterval(const ParticleSettings& settings)
{
	std::uniform_real_distribution<float> unit(0.0f, 1.0f);
	return std::lerp(settings.burstIntervalMin, settings.burstIntervalMax, unit(burstRandom));
}

float RenderScene::PickPulsePeakSize(const ParticleSettings& settings, bool strong)
{
	if (strong && settings.pulseStrongSize > 0.0f) { return settings.pulseStrongSize; }
	std::uniform_real_distribution<float> unit(0.0f, 1.0f);
	return std::lerp(settings.sizeMin, settings.sizeMax, unit(burstRandom));
}

void RenderScene::BuildBurstBirths(const ParticleSystemComponent& component, const ParticleSettings& settings, const Vector3& emitPosition, const Vector3& emitDirection, int count, int& lastFirstAtlasCell)
{
	burstBirths.clear();
	if (count <= 0) { return; }

	// 삭제된 점 객체는 건너뛰고, 섞어서 Burst마다 다른 점이 먼저 뽑히게 한다.
	burstPointCandidates.clear();
	for (const WeakObjectPtr<TransformComponent>& point : component.GetBurstPointReferences())
	{
		if (const TransformComponent* transform = point.Get()) { burstPointCandidates.push_back(transform); }
	}
	std::shuffle(burstPointCandidates.begin(), burstPointCandidates.end(), burstRandom);

	// 섞인 순서대로 앞서 고른 점들과 모두 떨어진 점만 남긴다. 앞부분 selectedCount개가 고른 점이다.
	const float minDistanceSquared = settings.burstPointSeparation * settings.burstPointSeparation;
	std::size_t selectedCount = 0;
	for (std::size_t candidate = 0; candidate < burstPointCandidates.size() && selectedCount < static_cast<std::size_t>(count); ++candidate)
	{
		const Vector3 position = burstPointCandidates[candidate]->GetWorldPosition();
		bool isFarEnough = true;
		for (std::size_t selected = 0; selected < selectedCount && isFarEnough; ++selected)
		{
			const Vector3 offset = burstPointCandidates[selected]->GetWorldPosition() - position;
			isFarEnough = offset.Dot(offset) >= minDistanceSquared;
		}
		if (isFarEnough) { burstPointCandidates[selectedCount++] = burstPointCandidates[candidate]; }
	}

	std::uniform_real_distribution<float> unit(0.0f, 1.0f);

	// 물결 지연: 물결 0은 0초, 물결 k는 물결 k-1에 간격 하나를 더한 시각이다. 간격은 물결마다 따로 골라 일정하게 보이지 않게 한다.
	const int waveCount = std::clamp(settings.burstWaveCount, 1, count);
	burstWaveDelays.clear();
	burstBirthOrder.resize(static_cast<std::size_t>(count));
	std::iota(burstBirthOrder.begin(), burstBirthOrder.end(), 0);
	if (waveCount > 1)
	{
		float waveDelay = 0.0f;
		for (int wave = 0; wave < waveCount; ++wave)
		{
			burstWaveDelays.push_back(waveDelay);
			waveDelay += std::lerp(settings.burstWaveIntervalMin, settings.burstWaveIntervalMax, unit(burstRandom));
		}

		// 출발점 순서(i % K)와 출생 시간이 묶이지 않도록 순번을 섞는다.
		std::shuffle(burstBirthOrder.begin(), burstBirthOrder.end(), burstRandom);
	}
	else
	{
		burstWaveDelays.push_back(0.0f);
	}

	// 속력과 수명 구간: 구간 번호를 섞어, 빈 칸이 모자라 앞 번호표만 태어나도 한쪽 구간으로 치우치지 않게 한다.
	if (settings.burstStratifySpeedLife)
	{
		burstSpeedLifeOrder.resize(static_cast<std::size_t>(count));
		std::iota(burstSpeedLifeOrder.begin(), burstSpeedLifeOrder.end(), 0);
		std::shuffle(burstSpeedLifeOrder.begin(), burstSpeedLifeOrder.end(), burstRandom);
	}

	// 아틀라스 칸: 섞은 묶음을 이어 붙여, 한 Burst 안에서 모든 칸을 한 번씩 쓰기 전에는 같은 칸이 나오지 않게 한다.
	// 앞 번호표만 태어나도 줄 0부터 쓰므로 태어난 입자끼리는 겹치지 않는다.
	const int cellCount = settings.atlasColumns * settings.atlasRows;
	const bool shufflesAtlas = settings.burstShuffleAtlas && cellCount > 1;
	if (shufflesAtlas)
	{
		burstAtlasOrder.resize(static_cast<std::size_t>(count));
		burstAtlasCells.resize(static_cast<std::size_t>(cellCount));
		for (int start = 0; start < count; start += cellCount)
		{
			std::iota(burstAtlasCells.begin(), burstAtlasCells.end(), 0);
			std::shuffle(burstAtlasCells.begin(), burstAtlasCells.end(), burstRandom);
			// 직전 Burst와 같은 칸으로 시작하지 않게 한다. 칸이 2개 이상이라 둘째 칸이 있다.
			if (start == 0 && burstAtlasCells[0] == lastFirstAtlasCell) { std::swap(burstAtlasCells[0], burstAtlasCells[1]); }
			const int copied = (std::min)(cellCount, count - start);
			std::copy_n(burstAtlasCells.begin(), copied, burstAtlasOrder.begin() + start);
		}
		lastFirstAtlasCell = burstAtlasOrder[0];
	}
	else
	{
		lastFirstAtlasCell = -1;
	}

	// 점이 개수보다 적으면 고른 점을 돌아가며 쓴다. 고른 점이 없으면 방출기 위치에서 나온다.
	burstBirths.resize(static_cast<std::size_t>(count));
	for (std::size_t index = 0; index < burstBirths.size(); ++index)
	{
		ParticleRendering::ParticleBirth& birth = burstBirths[index];
		Vector3 position = emitPosition;
		Vector3 direction = emitDirection;
		if (selectedCount > 0)
		{
			const TransformComponent* point = burstPointCandidates[index % selectedCount];
			position = point->GetWorldPosition();
			direction = point->GetUpVector();
		}
		birth.position = { position.x, position.y, position.z };
		const std::int64_t birthOrder = burstBirthOrder[index];
		const std::int64_t wave = birthOrder * waveCount / count;
		birth.delay = burstWaveDelays[static_cast<std::size_t>(wave)];
		if (settings.burstWaveSpread > 0.0f)
		{
			// 순번을 물결에 나눈 식을 역산해 각 물결의 첫 순번과 다음 물결의 첫 순번을 구한다.
			const std::int64_t waveStart = (wave * count + waveCount - 1) / waveCount;
			const std::int64_t waveEnd = ((wave + 1) * count + waveCount - 1) / waveCount;
			const float fraction = static_cast<float>(birthOrder - waveStart)
				/ static_cast<float>((std::max)(std::int64_t{1}, waveEnd - waveStart - 1));
			birth.delay += settings.burstWaveSpread * fraction;
		}
		birth.direction = { direction.x, direction.y, direction.z };
		// 0~1 사이 값이다(개수가 크면 float 반올림으로 1이 될 수 있으나 범위 끝값이라 문제없다). 꺼져 있으면 음수로 두어 셰이더가 따로 고른다.
		birth.speedLifeT = settings.burstStratifySpeedLife
			? (static_cast<float>(burstSpeedLifeOrder[index]) + unit(burstRandom)) / static_cast<float>(count)
			: -1.0f;
		birth.atlasCell = shufflesAtlas ? burstAtlasOrder[index] : -1;
		birth.horizontalSpeedMax = settings.burstHorizontalSpeedMax;
	}
}

void RenderScene::PrepareParticles(const SceneView& view, const Matrix4x4& viewMatrix, float deltaSeconds, PreComputeSlotAllocator& computeSlots, std::uint8_t layer)
{
	// 같은 프레임의 다음 레이어와 시간이 흐르지 않은 프레임(일시정지)은 계산 칸을 받지 않고 그리기만 한다.
	const bool simulates = deltaSeconds > 0.0f;

	// 칸이 모자라 계산하지도 그리지도 못한 방출기 수다.
	std::size_t skippedCount = 0;
	for (const ParticleSystemComponent* component : particleSystemComponents)
	{
		// 꺼진 객체와 에셋이 없는 방출기는 PrepareParticleBuffers가 항목을 지웠으므로 여기서 빠진다.
		const auto found = particleBuffers.find(component);
		if (found == particleBuffers.end() || found->second.buffers.bufferCount == 0) { continue; }

		const ParticleSettings& settings = component->GetEffect()->settings;
		ParticleBufferEntry& entry = found->second;
		// 번호표나 출생 표가 없는 Burst 방출기는 Burst 셰이더를 쓸 수 없다. 생성 실패는 이미 경고했다.
		if (settings.emitMode == ParticleEmitMode::Burst && !ParticleRendering::HasBurstBuffers(entry.buffers)) { continue; }

		const TransformComponent& transform = component->GetGameObject()->GetTransformComponent();

		if (simulates && settings.emitMode == ParticleEmitMode::Pulse)
		{
			// 계산 칸 없이 CPU가 입자 하나를 쓴다. 소스의 이번 프레임 Burst 여부와 흐른 시간은 UpdateParticleBursts가 먼저 정했다.
			const ParticleBufferEntry* source = FindParticleBurstSource(*component);
			if (source != nullptr && source->burstCountThisFrame > 0) { entry.pulsePeakSize = PickPulsePeakSize(settings, source->lastBurstStrong); }
			// 소스가 없거나 아직 터진 적이 없으면 평소 모습이다.
			const float elapsed = source != nullptr ? source->secondsSinceLastBurst.value_or(settings.pulseDuration) : settings.pulseDuration;
			const ParticleRendering::Particle pulse = ParticleRendering::MakePulse(settings, transform.GetWorldTransform(), elapsed, totalParticleSeconds, entry.pulsePeakSize, component->IsActive());
			if (!ParticleRendering::WritePulse(entry.buffers, pulse)) { Log::Write(LogLevel::Warning, "RenderScene", "Failed to update particle pulse buffer"); }
		}
		else if (simulates)
		{
			// 쉬는 방출기는 계산해도 바뀌는 입자가 없고 그려도 보이는 입자가 없어 칸을 받지 않는다. 칸은 등록 순서로 나누므로 쉬는 방출기가 앞에 있으면 활성 방출기가 칸을 못 받는다.
			if (IsParticleSystemIdle(*component, settings, entry)) { continue; }
			const std::optional<std::uint8_t> slot = computeSlots.Allocate();
			if (!slot.has_value())
			{
				++skippedCount;
				continue;
			}

			// 난수 씨앗으로만 쓰므로 프레임마다 달라지기만 하면 된다.
			const float randomTime = static_cast<float>(totalParticleSeconds);
			const Transform emitter = transform.GetWorldTransform();
			const Vector3 emitDirection = transform.GetUpVector();
			DtB_ParticleSim simulation = ParticleRendering::MakeSimulation(settings, emitter, emitDirection, deltaSeconds, randomTime);
			if (const TransformComponent* floor = component->GetFloorBouncePlane(); floor != nullptr && floor->IsOwnerActive())
			{
				simulation.floorBounceHeight = floor->GetWorldPosition().y;
				simulation.floorBounceRestitution = component->GetFloorBounceRestitution();
				simulation.floorBounceEnabled = 1u;
				simulation.floorBounceFriction = component->GetFloorBounceFriction();
			}

			bool firesNow = false;
			if (settings.emitMode == ParticleEmitMode::Burst)
			{
				// 쏘지 않는 프레임에도 계산한다. spawnCount가 0이면 살아 있는 파티클만 움직인다.
				// 개수는 UpdateParticleBursts가 활성일 때만 정한다. Once는 이미 비활성이 됐으므로 활성 여부를 다시 보지 않는다.
				firesNow = entry.burstCountThisFrame > 0;
				simulation.spawnCount = firesNow ? static_cast<std::uint32_t>(entry.burstCountThisFrame) : 0;
				simulation.burstBrightness = firesNow ? entry.burstBrightnessThisFrame : 1.0f;
			}
			else
			{
				// 0이면 새로 내보내지 않고, 살아 있는 파티클은 수명대로 사라진다.
				simulation.emitRatio = component->IsActive() ? 1.0f : 0.0f;
			}

			if (!StoreCustomDataBox(entry.simId, simulation))
			{
				Log::Write(LogLevel::Warning, "RenderScene", "Failed to store particle simulation data");
				Hakko::DataHub::LayerList[layer].actionPreComputes[*slot].csId = 0;
				continue;
			}
			// 실패하면 셰이더나 버퍼가 없는 것이며 이유는 등록과 생성 때 남겼다. 계산하지 못한 방출기는 그리지 않는다.
			if (!ParticleRendering::SetCompute(entry.buffers, layer, *slot, entry.simId)) { continue; }
			if (firesNow)
			{
				// 번호표를 0으로 되돌리고 이번 Burst의 출생 표를 올려야 i번째로 태어나는 입자가 i번째 줄을 읽는다.
				// 실패하면 지난 표와 번호표가 남아 이번 Burst가 나오지 않거나 지난 위치에서 나올 수 있다.
				// 태어나는 수는 버퍼 칸 수를 넘지 않으므로 그 뒤 줄은 필요 없다.
				const int birthCount = (std::min)(entry.burstCountThisFrame, static_cast<int>(entry.buffers.birthCount));
				BuildBurstBirths(*component, settings, emitter.position, emitDirection, birthCount, entry.lastBurstFirstAtlasCell);
				if (!ParticleRendering::BeginBurst(entry.buffers, std::span<const ParticleRendering::ParticleBirth>(burstBirths.data(), static_cast<std::size_t>(birthCount))))
				{
					Log::Write(LogLevel::Warning, "RenderScene", "Failed to update particle burst buffers");
				}
			}
		}

		// 숨긴 객체는 이 레이어에서 그리지만 않는다. 계산은 그대로 해서 다른 뷰포트와 시간이 어긋나지 않는다.
		if (view.hiddenGameObjects.contains(component->GetGameObject()) || !component->IsOwnerVisible()) { continue; }

		// 실패 이유는 PrepareParticleTextureProp이 남기며, 그때는 둥근 점으로 그린다.
		Hakko::DataHub::TexPropID texturePropID = 0;
		if (!HakkoResources::PrepareParticleTextureProp(component->GetEffect()->texture.get(), texturePropID)) { texturePropID = 0; }
		// 방출기 하나를 요청 하나로 그리므로 다른 반투명 요청과의 앞뒤는 방출 위치 한 점으로 정한다.
		const std::uint16_t depth = CalculateTranslucentDepth(Vector3{ 0.0f, 0.0f, 0.0f }, transform.GetWorldMatrix(), viewMatrix, view.camera.nearClipDistance, view.camera.farClipDistance);
		ParticleRendering::SendDraw(entry.buffers, settings.blendMode, texturePropID, depth, layer);
	}

	// 칸은 계산하는 레이어에서만 받으므로 경고 상태도 그 레이어에서만 바꾼다. 칸 수를 넘는 순간에만 한 번 경고한다.
	if (!simulates) { return; }
	if (skippedCount > 0)
	{
		if (!hasWarnedParticleSlotLimit)
		{
			Log::Write(LogLevel::Warning, "RenderScene", std::format("Not enough compute slots for particle systems; particles and fur share {} slots per layer", RENDER_BUILTIN_PRECOMPUTE_MAX));
		}
		hasWarnedParticleSlotLimit = true;
	}
	else
	{
		hasWarnedParticleSlotLimit = false;
	}
}

void RenderScene::AddSceneCaptureComponent(SceneCapture2DComponent* component)
{
	if (component == nullptr) { return; }
	if (std::find(sceneCaptureComponents.begin(), sceneCaptureComponents.end(), component) != sceneCaptureComponents.end()) { return; }

	sceneCaptureComponents.push_back(component);
}

void RenderScene::RemoveSceneCaptureComponent(SceneCapture2DComponent* component)
{
	std::erase(sceneCaptureComponents, component);
}

void RenderScene::CollectCaptureRequests(std::vector<SceneRenderRequest>& outRequests)
{
	for (SceneCapture2DComponent* component : sceneCaptureComponents)
	{
		if (!component->IsOwnerActive()) { continue; }
		if (std::optional<SceneRenderRequest> request = component->BuildRenderRequest())
		{
			outRequests.push_back(*request);
		}
	}
}

void RenderScene::PrepareBackground(const Vector3& backgroundColor, std::uint8_t layer) const
{
	Hakko::DataHub::TexID skyboxTextureID = 0;
	// 배경을 그리게 된 컴포넌트다. 이 GameObject의 회전으로 배경을 돌린다.
	const SkyboxComponent* chosenComponent = nullptr;
	for (const SkyboxComponent* component : skyboxComponents)
	{
		if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }

		// 큐브가 지정되면 6면은 보지 않는다. 등록에 실패하면 다음 컴포넌트로 넘어간다.
		const std::shared_ptr<const TextureCube>& cubemap = component->GetCubemap();
		if (IsAssetUsable(cubemap))
		{
			if (HakkoResources::PrepareTextureCube(*cubemap, skyboxTextureID))
			{
				chosenComponent = component;
				break;
			}
			continue;
		}

		const std::array<std::shared_ptr<const Texture2D>, 6>& faces = component->GetFaces();
		std::array<const Texture2D*, 6> textureFaces{};
		for (std::size_t index = 0; index < faces.size(); ++index)
		{
			textureFaces[index] = faces[index].get();
		}
		if (std::any_of(textureFaces.begin(), textureFaces.end(), [](const Texture2D* face) { return !IsAssetUsable(face); })) { continue; }

		if (HakkoResources::PrepareSkyboxTexture(textureFaces, skyboxTextureID))
		{
			chosenComponent = component;
			break;
		}
	}

	if (chosenComponent == nullptr)
	{
		Hakko::DataHub::SetLayerBackground(RESERVED_TEX_NONE_DIFFUSE_ID, 0.0f, layer);
		Hakko::DataHub::SetLayerBackgroundColor(backgroundColor.x, backgroundColor.y, backgroundColor.z, 1.0f, layer);
		return;
	}

	Hakko::DataHub::SetLayerBackground(skyboxTextureID, GetWorldYawRadians(*chosenComponent), layer);
	Hakko::DataHub::SetLayerBackgroundColor(1.0f, 1.0f, 1.0f, 1.0f, layer);
}

void RenderScene::PrepareEnvironmentLighting(const Vector3& viewPosition, std::uint8_t layer) const
{
	// 0은 렌더러 기본값이다. 반사와 확산은 검정 큐브, BRDF LUT는 렌더러가 만든 기본 표가 묶인다.
	Hakko::DataHub::Layer_IBL ibl{};
	float intensity = 1.0f;
	// IBL을 정한 컴포넌트가 붙은 GameObject의 +Y축 회전(라디안)이다. IBL이 없으면 0이다.
	float rotationY = 0.0f;
	bool hasIBL = false;

	// 렌더러가 레이어마다 IBL 한 벌만 받으므로, 보는 위치가 들어 있는 범위 하나를 화면 전체에 쓴다.
	for (const ReflectionCaptureComponent* component : reflectionCaptureComponents)
	{
		if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }
		const std::shared_ptr<const TextureCube>& cubemap = component->GetCubemap();
		if (!IsAssetUsable(cubemap)) { continue; }
		if (!component->ContainsWorldPoint(viewPosition)) { continue; }
		if (!PrepareBakedIBL(*cubemap, ibl)) { continue; }

		intensity = component->GetIntensity();
		rotationY = GetWorldYawRadians(*component);
		hasIBL = true;
		break;
	}

	if (!hasIBL)
	{
		for (const SkyLightComponent* component : skyLightComponents)
		{
			if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }
			if (component->GetSourceType() == SkyLightSourceType::Color)
			{
				// 모든 방향이 같은 색이라 반사와 확산에 같은 큐브를 쓰고, 회전은 결과에 영향이 없다.
				Hakko::DataHub::TexID textureID = 0;
				if (!HakkoResources::PrepareUniformEnvironment(component->GetColor(), layer, textureID)) { continue; }
				ibl.specularTexId = textureID;
				ibl.diffuseTexId = textureID;
			}
			else
			{
				const std::shared_ptr<const TextureCube>& cubemap = component->GetCubemap();
				if (!IsAssetUsable(cubemap)) { continue; }
				if (!PrepareBakedIBL(*cubemap, ibl)) { continue; }
			}

			intensity = component->GetIntensity();
			rotationY = GetWorldYawRadians(*component);
			break;
		}
	}

	// 매 프레임 보내 컴포넌트를 떼거나 끄거나 범위를 벗어난 다음 프레임에 이전 값이 남지 않게 한다.
	Hakko::DataHub::SetLayerIBL(ibl, layer);
	Hakko::DataHub::SetLayerEnv(intensity, rotationY, layer);
}

void RenderScene::PrepareFog(SceneViewMode viewMode, std::uint8_t layer) const
{
	// 컴포넌트의 density와 heightFalloff를 cm당 값으로 바꾸는 배율이다.
	constexpr float FogValueScale = 0.001f;

	Hakko::DataHub::RTB_SetFog fog{};
	fog.enable = false;
	// 언릿은 안개 컴포넌트를 보지 않고 끈 값을 보낸다.
	const bool usesFog = viewMode == SceneViewMode::Lit;
	for (const ExponentialHeightFogComponent* component : exponentialHeightFogComponents)
	{
		if (!usesFog) { break; }
		if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }
		const TransformComponent& transform = component->GetGameObject()->GetTransformComponent();

		const Vector3 color = component->GetColor();
		fog.enable = true;
		fog.color = { color.x, color.y, color.z };
		fog.density = component->GetDensity() * FogValueScale;
		fog.heightFalloff = component->GetHeightFalloff() * FogValueScale;
		// 높이 안개라 위치의 높이만 쓴다.
		fog.baseHeight = transform.GetWorldPosition().y;
		fog.startDistance = component->GetStartDistance();
		fog.cutoffDistance = component->GetCutoffDistance();
		fog.maxOpacity = component->GetMaxOpacity();
		break;
	}

	// 매 프레임 보내 안개를 떼거나 끈 다음 프레임에 이전 값이 남지 않게 한다.
	Hakko::DataHub::SendRTB(fog, layer);
}

bool RenderScene::CreateShadowAtlases(SceneShadowAtlases& outAtlases)
{
	outAtlases.directional = Hakko::DataHub::CreateShadowAtlas(L"DirectionalShadow", DirectionalShadowAtlasSize, DirectionalShadowAtlasGrid);
	outAtlases.local = Hakko::DataHub::CreateShadowAtlas(L"LocalShadow", LocalShadowAtlasSize, LocalShadowAtlasGrid);
	return outAtlases.directional.size != 0 && outAtlases.local.size != 0;
}

FramePreparationResult RenderScene::PrepareFrame(const SceneView& view, const ViewportRect& viewport, float projectionAspectRatio, const SceneShadowAtlases& shadowAtlases, std::uint8_t layer)
{
	if (layer >= localLightsByLayer.size() || layer >= Hakko::DataHub::LayerList.size())
	{
		Log::Write(LogLevel::Error, "RenderScene", "Scene render layer is not registered");
		return FramePreparationResult::Failed;
	}

	ClearDrawRequests(layer);

	// 양수 비교로 0 이하인 크기와 NaN을 거른다.
	if (!(viewport.width > 0.0f) || !(viewport.height > 0.0f)) { return FramePreparationResult::SkipFrame; }
	if (!(projectionAspectRatio > 0.0f) || !std::isfinite(projectionAspectRatio)) { return FramePreparationResult::SkipFrame; }

	// 지정한 레이어의 그리기 동작이 이 영역만 사용하도록 한다.
	Hakko::DataHub::SetLayerViewport(Hakko::DataHub::Layer_Viewport{ viewport.x, viewport.y, viewport.width, viewport.height }, layer);

	const Matrix4x4 viewMatrix = view.camera.CalculateViewMatrix();
	Matrix4x4 viewProjection;
	if (!PrepareCamera(view.camera, viewMatrix, projectionAspectRatio, viewProjection, layer))
	{
		return FramePreparationResult::SkipFrame;
	}

	PrepareBackground(view.backgroundColor, layer);
	PrepareEnvironmentLighting(view.camera.position, layer);
	PrepareFog(view.viewMode, layer);
	const std::optional<Vector3> shadowDirection = PrepareGlobalLight(layer);

	// Burst 결정을 조명 준비 전에 해서 섬광과 불꽃이 같은 시간을 쓰게 한다. 버퍼 준비는 조명에 의존하지 않는다.
	PrepareParticleBuffers();
	// 이번 레이어가 쓸 파티클 시간이다. 같은 프레임의 다음 레이어와 일시정지 중에는 0이다.
	const float particleDeltaSeconds = std::exchange(pendingParticleSeconds, 0.0f);
	UpdateParticleBursts(particleDeltaSeconds);

	if (!PrepareLocalLights(view.camera, viewMatrix, projectionAspectRatio, layer))
	{
		Log::Write(LogLevel::Error, "RenderScene", "Failed to prepare local lights");
		return FramePreparationResult::Failed;
	}

	if (!PrepareStaticMeshResources())
	{
		return FramePreparationResult::Failed;
	}
	PrepareFurBuffers();

	const float shadowDistance = (std::min)(DirectionalShadowDistanceCm, view.camera.farClipDistance);
	const bool hasDirectionalShadow = layer == 0U && shadowDirection.has_value() && shadowDistance > view.camera.nearClipDistance;
	DirectX::XMMATRIX furBodyLightViewProj = DirectX::XMMatrixIdentity();
	FrameShadowPasses shadowPasses;
	if (hasDirectionalShadow && !PrepareDirectionalShadow(view.camera, projectionAspectRatio, *shadowDirection, shadowDistance, shadowAtlases.directional, shadowPasses, furBodyLightViewProj))
	{
		Log::Write(LogLevel::Error, "RenderScene", "Failed to prepare directional shadow cascade");
		return FramePreparationResult::Failed;
	}

	const Frustum cameraFrustum = Frustum::FromViewProjection(viewProjection);
	// 몸통 자기 그림자와 로컬 조명 그림자는 해 그림자와 같은 레이어 0에서만 그린다. 털 프리셋은 몸통 자기 그림자를 고른 털 재질이 있을 때만 켜고,
	// 그중 해 시점 몸통 맵은 방향광 그림자가 있을 때만 그린다.
	if (layer == 0U)
	{
		const bool hasBodyFur = std::ranges::any_of(meshRecords, [](const MeshRenderRecord& record) { return HasFurBodySelfShadow(record.furEntries); });
		// 털 프리셋이 로컬 칸을 복사하므로 로컬 그림자를 먼저 준비한다.
		PrepareLocalShadows(view.camera, cameraFrustum, shadowAtlases.local, shadowPasses);
		PrepareFurShadowPreset(hasBodyFur, hasDirectionalShadow ? &furBodyLightViewProj : nullptr, shadowAtlases.local, shadowPasses);
		// 털 몸통 칸은 털 프리셋에 복사된 자리를 덮어쓰므로 복사 뒤에 고른다.
		if (shadowPasses.furPreset)
		{
			CollectFurShadowReceivers(view, cameraFrustum);
			PrepareFurLocalShadows(shadowPasses);
		}
		else
		{
			// Body 털이 다시 나타날 때 오래전 조명을 우대하지 않도록 잊는다.
			furBodyShadowLights.clear();
		}
	}

	// 털은 캐릭터 모습이라 방출기보다 먼저 칸을 받는다. 털 칸은 PrepareDrawRequests가 화면에 보이는 털만 받고, 칸이 모자라면 남은 방출기가 그려지지 않는다.
	PreComputeSlotAllocator computeSlots(layer);

	// 털은 파티클과 같은 시간을 쓰되, 큰 시간 한 번에 털끝이 튀지 않게 FurViewer처럼 1/30초까지만 진행한다.
	const float furDeltaSeconds = (std::min)(particleDeltaSeconds, MaxFurDeltaSeconds);
	if (!PrepareDrawRequests(view, viewMatrix, cameraFrustum, shadowPasses, furDeltaSeconds, computeSlots, layer))
	{
		return FramePreparationResult::Failed;
	}
	PrepareParticles(view, viewMatrix, particleDeltaSeconds, computeSlots, layer);

	// 지난 프레임에 쓰던 칸이나 같은 레이어를 쓰던 다른 World의 칸이 계속 돌지 않게 끈다.
	computeSlots.DisableUnused();

	return FramePreparationResult::Ready;
}

bool RenderScene::PrepareStaticMeshResources()
{
	// 지난 Render가 메시를 옮겼으면 번호가 바뀌어 아래에서 모든 기록이 ID를 다시 받는다.
	const std::uint64_t meshIdVersion = HakkoResources::UpdateMeshIdVersion();
	for (MeshRenderRecord& record : meshRecords)
	{
		const StaticMeshComponent* component = record.component;
		const std::shared_ptr<const StaticMesh>& mesh = component->GetStaticMesh();

		if (!IsAssetUsable(mesh)) { continue; }

		// 메시나 번호가 바뀐 기록만 등록하고 ID를 받는다. 둘 다 같으면 지난번 ID를 쓴다.
		if (record.meshId == 0 || record.meshIdInstanceID != mesh->GetInstanceID() || record.meshIdVersion != meshIdVersion)
		{
			const Hakko::DataHub::MeshID meshId = HakkoResources::PrepareStaticMesh(*mesh);
			if (meshId == 0) { return false; }
			record.meshId = meshId;
			record.meshIdInstanceID = mesh->GetInstanceID();
			record.meshIdVersion = meshIdVersion;
		}

		// 지난번 준비 때와 메시, 슬롯별 실제 재질이 같으면 건너뛴다. 매 프레임 할당하지 않도록 기록과 바로 비교한다.
		// 그리기 경로도 보이는 섹션을 다시 준비하므로 여기서 빠져도 그리기는 맞다.
		const auto getMaterialInstanceID = [component](std::size_t slotIndex) -> std::uint64_t
		{
			const std::shared_ptr<const Material>& material = component->GetActiveMaterial(slotIndex);
			return material != nullptr ? material->GetInstanceID() : 0;
		};
		const std::size_t slotCount = component->GetMaterialSlotCount();
		PreparedMaterialResources& prepared = record.preparedMaterials;
		bool isPrepared = prepared.meshInstanceID == mesh->GetInstanceID() && prepared.materialInstanceIDs.size() == slotCount;
		for (std::size_t slotIndex = 0; isPrepared && slotIndex < slotCount; ++slotIndex)
		{
			isPrepared = prepared.materialInstanceIDs[slotIndex] == getMaterialInstanceID(slotIndex);
		}
		if (isPrepared) { continue; }

		// 그리기 경로(PrepareDrawRequests)와 같은 함수로 준비해 같은 ID를 재사용하게 한다. 실패하면 기록을 바꾸지 않아 다음 프레임에 다시 시도한다.
		const bool isSkinned = !mesh->skinWeights.empty();
		for (std::size_t slotIndex = 0; slotIndex < slotCount; ++slotIndex)
		{
			const Material* material = component->GetActiveMaterial(slotIndex).get();

			Hakko::DataHub::TexPropID texturePropID = 0;
			if (!HakkoResources::PrepareTextureProp(material, texturePropID)) { return false; }

			Hakko::DataHub::DrawPropID drawPropID = 0;
			if (!HakkoResources::PrepareMaterialDrawProp(material, isSkinned, drawPropID)) { return false; }
		}

		prepared.meshInstanceID = mesh->GetInstanceID();
		prepared.materialInstanceIDs.resize(slotCount);
		for (std::size_t slotIndex = 0; slotIndex < slotCount; ++slotIndex)
		{
			prepared.materialInstanceIDs[slotIndex] = getMaterialInstanceID(slotIndex);
		}
	}

	return true;
}

void RenderScene::PrepareFurBuffers()
{
	for (MeshRenderRecord& record : meshRecords)
	{
		const StaticMeshComponent* component = record.component;
		const std::shared_ptr<const StaticMesh>& mesh = component->GetStaticMesh();

		// 이번 프레임에 있어야 할 묶음이다. 재질이 처음 나온 섹션 순서를 따른다.
		std::vector<FurBufferEntry> wanted;
		if (component->IsOwnerActive() && IsAssetUsable(mesh))
		{
			for (std::size_t sectionIndex = 0; sectionIndex < mesh->GetSectionCount(); ++sectionIndex)
			{
				const std::shared_ptr<const Material>& material = component->GetActiveMaterial(mesh->GetSection(sectionIndex).materialIndex);
				if (material == nullptr || material->parameters.shadingModel != MaterialShadingModel::Fur) { continue; }

				const auto group = std::ranges::find(wanted, material, &FurBufferEntry::material);
				if (group != wanted.end()) { group->sectionIndices.push_back(sectionIndex); }
				else { wanted.push_back({ mesh, material, { sectionIndex }, {} }); }
			}
		}

		const auto isSameGroup = [](const FurBufferEntry& left, const FurBufferEntry& right)
		{
			return left.mesh == right.mesh && left.material == right.material && left.sectionIndices == right.sectionIndices;
		};
		// 둘 다 비어 있는 경우도 같다고 본다.
		if (std::ranges::equal(record.furEntries, wanted, isSameGroup)) { continue; }

		// 하나라도 바뀌면 컴포넌트의 묶음을 모두 다시 만든다. 재질 전환이나 메시 교체처럼 드문 일이라 묶음별로 맞추지 않는다.
		ReleaseFurBufferEntries(record.furEntries);
		record.furEntries.clear();
		if (wanted.empty()) { continue; }

		for (FurBufferEntry& entry : wanted)
		{
			entry.buffers = FurRendering::CreateFurBuffers(L"Fur_" + std::to_wstring(nextFurBufferNumber++), *entry.mesh, entry.sectionIndices);
		}
		record.furEntries = std::move(wanted);
	}
}

void RenderScene::ReleaseFurBufferEntries(const std::vector<FurBufferEntry>& entries)
{
	for (const FurBufferEntry& entry : entries)
	{
		FurRendering::ReleaseFurBuffers(entry.buffers);
		// 0이면 아무것도 하지 않는다.
		for (const Hakko::DataHub::DataBoxID furParamsId : entry.furParamsIdsByLayer) { Hakko::DataHub::DataBoxCustomizer::RemoveDataBox<DtB_Fur>(furParamsId); }
		Hakko::DataHub::DataBoxCustomizer::RemoveDataBox<DtB_FurSim>(entry.simId);
		Hakko::DataHub::DataBoxCustomizer::RemoveDataBox<DtB_FurSim>(entry.skinOnlySimId);
	}
}

void RenderScene::ResetParticleSimulation(const ParticleSystemComponent* component)
{
	const auto found = particleBuffers.find(component);
	if (found == particleBuffers.end()) { return; }

	found->second.needsRebuild = true;
}

void RenderScene::ResetFurSimulation(const StaticMeshComponent* component)
{
	const auto found = std::ranges::find(meshRecords, component, &MeshRenderRecord::component);
	if (found == meshRecords.end()) { return; }

	for (FurBufferEntry& entry : found->furEntries) { entry.needsReset = true; }
}

Hakko::DataHub::DataBoxID RenderScene::PrepareToonDraw(std::vector<Hakko::DataHub::DataBoxID>& toonParamsIds, std::size_t sectionIndex, std::size_t sectionCount, const ToonShadeParameters& toon, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID)
{
	outDrawPropID = FurRendering::FindPlainToonDrawProp(isSkinned);
	if (outDrawPropID == 0)
	{
		Log::Write(LogLevel::Warning, "RenderScene", "Toon draw setting is missing, drawing with the default material");
		return 0;
	}

	// 섹션을 건너뛰어도 칸이 어긋나지 않게 섹션 수만큼 미리 늘려 둔다.
	if (toonParamsIds.size() < sectionCount) { toonParamsIds.resize(sectionCount, 0); }
	Hakko::DataHub::DataBoxID& id = toonParamsIds[sectionIndex];
	if (!StoreCustomDataBox(id, FurRendering::MakePlainToonParams(toon)))
	{
		Log::Write(LogLevel::Warning, "RenderScene", "Failed to store toon material data, drawing with the default material");
		return 0;
	}
	return id;
}

bool RenderScene::HasFurBodySelfShadow(const std::vector<FurBufferEntry>& entries)
{
	return std::ranges::any_of(entries, [](const FurBufferEntry& entry) { return entry.material != nullptr && UsesFurBodySelfShadow(entry.material->parameters.fur); });
}

bool RenderScene::PrepareFurDraw(FurBufferEntry& entry, Hakko::DataHub::DataBoxID generalId, Hakko::DataHub::DataBoxID boneDataId, const DirectX::XMMATRIX& shaderWorldMatrix, float deltaSeconds, const ShadowCasterTargets& shadowTargets, bool drawBodyShadow, std::uint32_t furViewFlags, PreComputeSlotAllocator& computeSlots, std::uint8_t layer)
{
	if (entry.buffers.bufferCount == 0) { return false; }

	const MaterialParameters& parameters = entry.material->parameters;
	// 등록 실패 로그는 FurRendering::RegisterShaders가 남긴다.
	const Hakko::DataHub::DrawPropID drawProp = FurRendering::FindShellDrawProp(parameters.fur.lightingStyle == FurLightingStyle::Toon);
	if (drawProp == 0) { return false; }

	// 실패 이유는 PrepareFurTextureProp이 남긴다.
	Hakko::DataHub::TexPropID texProp = 0;
	if (!HakkoResources::PrepareFurTextureProp(entry.material.get(), texProp)) { return false; }

	Hakko::DataHub::DataBoxID& furParamsId = entry.furParamsIdsByLayer[layer];
	if (!StoreCustomDataBox(furParamsId, FurRendering::MakeFurParams(parameters.fur, parameters.toon, parameters.furMaskTexture != nullptr, furViewFlags)))
	{
		Log::Write(LogLevel::Warning, "RenderScene", "Failed to store fur material data");
		return false;
	}

	DirectX::XMFLOAT4X4 worldMatrix;
	DirectX::XMStoreFloat4x4(&worldMatrix, shaderWorldMatrix);
	const bool hasMoved = std::memcmp(&worldMatrix, &entry.computedWorldMatrix, sizeof(worldMatrix)) != 0;
	// 시간이 흐르면 털끝이 스스로 따라오므로 쉬는 자리로 되돌리지 않는다. 일시정지 중 옮긴 객체는 털이 늘어나지 않게 되돌린다.
	const bool reset = entry.needsReset || (deltaSeconds <= 0.0f && hasMoved);
	const bool simulates = deltaSeconds > 0.0f || reset;
	// 스킨 메시는 객체가 그대로여도 뼈가 움직이면 피부가 움직이므로, 털을 흔들지 않는 레이어에서도 피부 위치를 다시 계산한다.
	const bool skinsOnly = !simulates && boneDataId != 0;
	if (simulates || skinsOnly)
	{
		// 값을 먼저 맞춘다. 칸을 받은 뒤 실패하면 그 칸이 지난 프레임 설정으로 남기 때문이다.
		// 스키닝 전용은 상자를 따로 써서, 같은 프레임 앞 레이어가 시뮬레이션 상자에 쓴 시간 값을 덮지 않는다.
		Hakko::DataHub::DataBoxID& simId = skinsOnly ? entry.skinOnlySimId : entry.simId;
		const float simulationDeltaSeconds = (reset || skinsOnly) ? 0.0f : deltaSeconds;
		const DtB_FurSim simulationData = FurRendering::MakeFurSim(parameters.fur, entry.buffers.vertexCount, simulationDeltaSeconds, reset);
		if (!StoreCustomDataBox(simId, simulationData))
		{
			Log::Write(LogLevel::Warning, "RenderScene", "Failed to store fur simulation data");
			return false;
		}

		const std::optional<std::uint8_t> slot = computeSlots.Allocate();
		if (!slot.has_value())
		{
			// 매 프레임 일어날 수 있어 장면마다 한 번만 남긴다.
			if (!hasWarnedFurSlotLimit) { Log::Write(LogLevel::Warning, "RenderScene", std::format("Not enough compute slots for fur; fur sections are drawn without fur. Particles and fur share {} slots per layer", RENDER_BUILTIN_PRECOMPUTE_MAX)); }
			hasWarnedFurSlotLimit = true;
			return false;
		}
		if (!FurRendering::SetCompute(entry.buffers, layer, *slot, generalId, simId, boneDataId))
		{
			Log::Write(LogLevel::Warning, "RenderScene", "Failed to set fur compute");
			return false;
		}

		// 스키닝만 한 계산은 털끝을 옮기지 않으므로 이동 기준으로 삼지 않는다.
		if (simulates)
		{
			entry.needsReset = false;
			entry.computedWorldMatrix = worldMatrix;
		}
	}

	FurRendering::ShellDraw draw;
	draw.generalId = generalId;
	draw.furParamsId = furParamsId;
	draw.texProp = texProp;
	draw.drawProp = drawProp;
	draw.shellCount = static_cast<std::uint32_t>(parameters.fur.shellCount);
	if (!FurRendering::SendShellDraw(entry.buffers, draw, layer))
	{
		Log::Write(LogLevel::Warning, "RenderScene", "Failed to send fur shell draw");
		return false;
	}

	// 셸은 이미 보냈으므로 그림자가 실패해도 털로 그린다. 같은 이유로 실패하므로 경고는 한 번만 남긴다.
	if (shadowTargets.Any() || drawBodyShadow)
	{
		// 일반 메시처럼 해 그림자 캐스케이드와 로컬 조명 칸에 넣는다. Body는 피부 겹(인스턴스 0)만 보낸다.
		FurRendering::ShellDraw shadowDraw = draw;
		if (parameters.fur.shadowCast == FurShadowCast::Body) { shadowDraw.shellCount = 0; }
		// 털 몸통 칸과 해 시점 털 몸통 맵에는 재질 설정과 상관없이 피부 겹만 넣는다. 그 칸을 읽는 털이 자기 털끝 얼룩을 받지 않게 하려는 칸이다.
		FurRendering::ShellDraw bodyDraw = draw;
		bodyDraw.shellCount = 0;

		Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[layer];
		bool sent = true;
		for (std::size_t index = 0; index < shadowTargets.cascadeCount; ++index)
		{
			sent = FurRendering::SendShellShadow(entry.buffers, shadowDraw, target.actionGlobalSDWs[shadowTargets.cascades[index]]) && sent;
		}
		for (std::size_t index = 0; index < shadowTargets.localCount; ++index)
		{
			sent = FurRendering::SendShellShadow(entry.buffers, shadowDraw, target.actionLocalSDWs[shadowTargets.localTiles[index]]) && sent;
		}
		for (std::size_t index = 0; index < shadowTargets.furBodyLocalCount; ++index)
		{
			sent = FurRendering::SendShellShadow(entry.buffers, bodyDraw, target.actionLocalSDWs[shadowTargets.furBodyLocalTiles[index]]) && sent;
		}
		if (drawBodyShadow)
		{
			sent = FurRendering::SendShellShadow(entry.buffers, bodyDraw, target.actionLocalSDWs[FurBodyShadowTile]) && sent;
		}
		if (!sent) { Log::Write(LogLevel::Warning, "RenderScene", "Failed to send fur shadow"); }
	}
	return true;
}

bool RenderScene::PrepareCamera(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, Matrix4x4& outViewProjection, std::uint8_t layer)
{
	Matrix4x4 projectionMatrix;
	if (!cameraViewInfo.CalculateProjectionMatrix(aspectRatio, projectionMatrix)) { return false; }

	const Matrix4x4 viewProjectionMatrix = viewMatrix * projectionMatrix;

	Hakko::DataHub::RTB_SetCamera camera{};
	camera.view = ToShaderMatrix(viewMatrix);
	camera.proj = ToShaderMatrix(projectionMatrix);
	camera.viewProj = ToShaderMatrix(viewProjectionMatrix);
	camera.eyePos = { cameraViewInfo.position.x, cameraViewInfo.position.y, cameraViewInfo.position.z };
	Hakko::DataHub::SendRTB(camera, layer);

	outViewProjection = viewProjectionMatrix;
	return true;
}

std::optional<Vector3> RenderScene::PrepareGlobalLight(std::uint8_t layer)
{
	Hakko::DataHub::RTB_SetGlobalLight light{};

	// 사용할 조명이 없어도 이전 프레임의 빛이 남지 않게 한다.
	// 엔진은 단색 환경광(g_LAmb)을 쓰지 않는다. 환경광은 SkyLightComponent가 IBL로 준다.
	light.ambient = { 0.0f, 0.0f, 0.0f, 1.0f };
	light.direction = { 0.0f, 0.0f, 1.0f };
	light.color = { 0.0f, 0.0f, 0.0f, 1.0f };

	std::optional<Vector3> shadowDirection;
	for (const LightComponent* lightComponent : lightComponents)
	{
		if (!lightComponent->IsEnabled() || !lightComponent->IsOwnerVisible()) { continue; }

		if (const DirectionalLightComponent* component = dynamic_cast<const DirectionalLightComponent*>(lightComponent))
		{
			Vector3 direction;
			if (component->GetLightDirection(direction))
			{
				const Vector3 color = component->GetColor();
				const float intensity = component->GetIntensity();
				light.direction = { direction.x, direction.y, direction.z };
				light.color = { color.x * intensity, color.y * intensity, color.z * intensity, 1.0f };
				// 그림자를 끈 방향광도 빛은 비추고 그림자 방향만 돌려주지 않는다.
				if (component->CastsShadow()) { shadowDirection = direction; }
				break;
			}
		}
	}

	Hakko::DataHub::SendRTB(light, layer);
	return shadowDirection;
}

bool RenderScene::PrepareDirectionalShadow(const CameraViewInfo& cameraViewInfo, float aspectRatio, const Vector3& lightDirection, float shadowDistance, const Hakko::DataHub::ShadowAtlas& shadowAtlas, FrameShadowPasses& outPasses, DirectX::XMMATRIX& outFurBodyLightViewProj)
{
	const float lengthSquared = lightDirection.Dot(lightDirection);
	if (!(lengthSquared > 0.0f) || !std::isfinite(lengthSquared) || shadowAtlas.grid == 0) { return false; }
	const Vector3 lightForward = lightDirection / std::sqrt(lengthSquared);

	const Matrix4x4 cameraRotation = Matrix4x4::CreateFromQuaternion(cameraViewInfo.rotation);
	const Vector3 cameraForward{ cameraRotation.m[2][0], cameraRotation.m[2][1], cameraRotation.m[2][2] };
	const float nearDepth = cameraViewInfo.nearClipDistance;

	// 털 몸통 그림자는 그림자 거리 전체를 한 장으로 덮는다. 구간 가운데를 영역 중심으로 삼는다.
	const Vector3 furBodyCenter = cameraViewInfo.position + cameraForward * std::midpoint(nearDepth, shadowDistance);
	outFurBodyLightViewProj = ToShaderMatrix(CreateDirectionalLightViewProjection(furBodyCenter, lightForward, FurBodyShadowViewSizeCm));

	// 조명 시점의 오른쪽과 위쪽 축이다. 영역 중심을 이 축 위에서 텍셀 단위로 맞춘다.
	const Matrix4x4 lightAxes = CreateLightViewMatrix(Vector3{}, lightForward);
	const Vector3 lightRight{ lightAxes.m[0][0], lightAxes.m[1][0], lightAxes.m[2][0] };
	const Vector3 lightUp{ lightAxes.m[0][1], lightAxes.m[1][1], lightAxes.m[2][1] };
	const float cascadeResolution = static_cast<float>(shadowAtlas.size / shadowAtlas.grid);

	// 캐스케이드 i의 깊이 몫은 지수의 i 제곱에 비례한다(1, 2, 4, 8).
	float totalWeight = 0.0f;
	for (std::uint8_t cascade = 0; cascade < DirectionalCascadeCount; ++cascade) { totalWeight += std::pow(DirectionalCascadeDistributionExponent, static_cast<float>(cascade)); }

	float splitNear = nearDepth;
	float accumulatedWeight = 0.0f;
	for (std::uint8_t cascade = 0; cascade < DirectionalCascadeCount; ++cascade)
	{
		accumulatedWeight += std::pow(DirectionalCascadeDistributionExponent, static_cast<float>(cascade));
		const bool isLast = cascade + 1 == DirectionalCascadeCount;
		const float splitFar = isLast ? shadowDistance : nearDepth + (shadowDistance - nearDepth) * accumulatedWeight / totalWeight;

		// 구로 감싸 카메라를 돌려도 영역 크기가 같게 하고, 중심을 텍셀 크기 단위로 내려 카메라를 옮겨도 텍셀 격자가 움직이지 않게 한다.
		const CascadeSphere sphere = CalculateCascadeSphere(cameraViewInfo, aspectRatio, splitNear, splitFar);
		const float viewSize = sphere.radius * 2.0f;
		const float texelSize = viewSize / cascadeResolution;
		Vector3 center = cameraViewInfo.position + cameraForward * sphere.centerDepth;
		const float rightOffset = center.Dot(lightRight);
		const float upOffset = center.Dot(lightUp);
		center += lightRight * (std::floor(rightOffset / texelSize) * texelSize - rightOffset);
		center += lightUp * (std::floor(upOffset / texelSize) * texelSize - upOffset);

		Hakko::DataHub::RTB_SetShadowCascade shadow{};
		shadow.cascade = cascade;
		shadow.atlas = shadowAtlas;
		const Matrix4x4 lightViewProjection = CreateDirectionalLightViewProjection(center, lightForward, viewSize);
		shadow.lightViewProj = ToShaderMatrix(lightViewProjection);
		shadow.splitEnd = splitFar;
		Hakko::DataHub::SendRTB(shadow);

		const Hakko::DataHub::RTB_ActionDraw& action = Hakko::DataHub::LayerList[0].actionGlobalSDWs[cascade];
		if (!action.output.useDS || action.actionDataBoxId == 0) { return false; }
		// 조명 시야는 해 쪽으로 깊이 범위 절반만큼 늘어나 화면 밖에서 화면 안으로 그림자를 드리우는 물체도 안쪽으로 판정한다.
		outPasses.cascadeFrustums[cascade] = Frustum::FromViewProjection(lightViewProjection);
		splitNear = splitFar;
	}
	// 모든 장을 켠 뒤에만 수를 정해, 실패한 프레임에 일부 장만 쓰지 않게 한다.
	outPasses.cascadeCount = DirectionalCascadeCount;
	return true;
}

void RenderScene::PrepareFurShadowPreset(bool hasBodyFur, const DirectX::XMMATRIX* sunViewProj, const Hakko::DataHub::ShadowAtlas& localShadowAtlas, FrameShadowPasses& passes)
{
	if (!hasBodyFur || Hakko::DataHub::LayerList.empty()) { return; }
	Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[0];

	if (furBodyShadowPresetId == 0) { furBodyShadowPresetId = Hakko::DataHub::AddDataBox(Hakko::DataHub::DtB_ShadowPreset()); }
	// 스위치(useDS)는 프레임 시작에 Engine이 끄므로 켜지 못하면 그대로 둔다.
	if (furBodyShadowPresetId == 0) { return; }

	// 해 시점 몸통 맵은 방향광 그림자가 있고 로컬 아틀라스가 만들어졌을 때만 그린다.
	const Hakko::DataHub::ShadowAtlas& atlas = localShadowAtlas;
	const Hakko::DataHub::TexID texId = sunViewProj != nullptr && atlas.size != 0 ? Hakko::DataHub::GetTexId(atlas.name) : 0;

	Hakko::DataHub::DtB_ShadowPreset preset{};
	if (texId != 0)
	{
		// 프리셋의 global 칸이 이 맵을 가리키면 셰이더(GlobalShadowPreset)가 해 그림자 대신 읽는다.
		// lightSlot은 이 칸을 쓴다는 표시로만 쓰이며 0이면 셰이더가 원래 해 그림자를 읽는다.
		// 구역의 UV 크기와 왼쪽 위 위치다. 칸 단위 값을 아틀라스 비율로 바꾼다.
		const float cellUV = 1.0f / static_cast<float>(atlas.grid);
		preset.global.lightViewProj = *sunViewProj;
		preset.global.shadowTile = DirectX::XMFLOAT4{ FurBodyShadowCellCount * cellUV, FurBodyShadowCellCount * cellUV, FurBodyShadowCellX * cellUV, FurBodyShadowCellY * cellUV };
		preset.global.lightSlot = 1;
	}
	// 이 프리셋을 읽는 털 캐릭터도 로컬 조명 그림자를 받도록 이번 프레임 기본 프리셋(PrepareLocalShadows가 채움)의 로컬 칸을 복사한다.
	// 칸 값은 렌더러가 계산한 것을 그대로 쓴다. 프리셋을 매 프레임 새로 채우므로 지난 프레임 칸은 남지 않는다.
	const Hakko::DataHub::DataBoxID localPresetId = target.shadowPresets[LocalShadowPresetSlot];
	if (localPresetId != 0 && localPresetId < Hakko::DataHub::RenderShadowPresetList.size())
	{
		std::ranges::copy(Hakko::DataHub::RenderShadowPresetList[localPresetId].locals, std::begin(preset.locals));
	}
	// 프리셋 없이 맵만 그려지지 않도록 프리셋을 먼저 갱신하고 성공했을 때만 맵 스위치를 켠다.
	if (!Hakko::DataHub::UpdateDataBox(furBodyShadowPresetId, preset)) { return; }

	// 다른 장면이 레이어 0을 쓴 뒤에도 맞도록 매 프레임 칸을 다시 꽂는다.
	Hakko::DataHub::RTB_SetShadowPreset presetRequest{};
	presetRequest.shadowPreset = furBodyShadowPresetId;
	presetRequest.slot = FurBodyShadowPresetSlot;
	Hakko::DataHub::SendRTB(presetRequest, FurBodyShadowLayer);
	passes.furPreset = true;

	if (texId == 0) { return; }

	// 렌더러의 해 그림자 액션 설정(SetShadowActionTile)과 같게, 구역을 지우고 해 시점으로 그린다. 렌더러는 그리기 영역만 지운다.
	Hakko::DataHub::RTB_ActionDraw& action = target.actionLocalSDWs[FurBodyShadowTile];
	const float cellSize = static_cast<float>(atlas.size / atlas.grid);
	action.output.useDS = true;
	action.output.DSTex = texId;
	action.output.dsLoadOpt = Hakko::DataHub::Action_Output_LoadOption_Clear;
	action.viewport = Hakko::DataHub::Action_Viewport{ FurBodyShadowCellX * cellSize, FurBodyShadowCellY * cellSize, FurBodyShadowCellCount * cellSize, FurBodyShadowCellCount * cellSize };
	Hakko::DataHub::DtB_ShadowView shadowView{};
	shadowView.viewProj = *sunViewProj;
	if (action.actionDataBoxId == 0) { action.actionDataBoxId = Hakko::DataHub::AddDataBox(shadowView); }
	else { Hakko::DataHub::UpdateDataBox(action.actionDataBoxId, shadowView); }
	target.localShadowTexId = texId;
	passes.furBodySun = true;
}

void RenderScene::CollectFurShadowReceivers(const SceneView& view, const Frustum& cameraFrustum)
{
	furShadowReceivers.clear();
	for (const MeshRenderRecord& record : meshRecords)
	{
		const StaticMeshComponent* component = record.component;
		const std::vector<FurBufferEntry>& entries = record.furEntries;
		// PrepareDrawRequests와 같은 기준으로 그리지 않는 객체와 털이 없는 컴포넌트는 뺀다.
		if (entries.empty() || view.hiddenGameObjects.contains(component->GetGameObject()) || !component->IsOwnerVisible()) { continue; }

		// 몸통 자기 그림자를 고른 털 섹션 중 가장 긴 털 길이다. 음수면 그런 섹션이 없다.
		float furLength = -1.0f;
		for (const FurBufferEntry& entry : entries)
		{
			if (entry.material == nullptr || !UsesFurBodySelfShadow(entry.material->parameters.fur)) { continue; }
			furLength = (std::max)(furLength, entry.material->parameters.fur.length);
		}
		if (furLength < 0.0f) { continue; }

		const std::shared_ptr<const StaticMesh>& mesh = component->GetStaticMesh();
		const TransformComponent& transform = component->GetGameObject()->GetTransformComponent();
		if (!IsAssetUsable(mesh)) { continue; }

		const auto bounds = meshBounds.try_emplace(mesh->GetInstanceID());
		if (bounds.second) { bounds.first->second = mesh->CalculateLocalBounds(); }
		AABB worldBounds = bounds.first->second.Transformed(transform.GetWorldMatrix());
		// 털끝과 바인드 자세 밖으로 움직인 팔다리까지 들어가도록 넓힌다.
		const float margin = (std::isfinite(furLength) ? furLength : 0.0f) + FurReceiverMarginCm;
		const Vector3 extent{ margin, margin, margin };
		worldBounds.minimum = worldBounds.minimum - extent;
		worldBounds.maximum = worldBounds.maximum + extent;
		if (cameraFrustum.IsOutside(worldBounds)) { continue; }

		furShadowReceivers.push_back(worldBounds);
	}
}

void RenderScene::PrepareFurLocalShadows(FrameShadowPasses& passes)
{
	if (furShadowReceivers.empty() || passes.shadowLightCount == 0 || Hakko::DataHub::LayerList.empty())
	{
		furBodyShadowLights.clear();
		return;
	}
	const std::vector<RenderSceneLocalLight>& lights = localLightsByLayer[FurBodyShadowLayer].lights;

	// 시야가 털 상자에 닿는 조명과, 닿는 털 상자 중심에서 잰 점수 중 가장 큰 값이다.
	struct Candidate
	{
		std::size_t shadowLight = 0;
		float score = 0.0f;
	};
	std::array<Candidate, RENDER_SHADOW_PRESET_LOCAL_MAX> candidates{};
	std::size_t candidateCount = 0;
	for (std::size_t index = 0; index < passes.shadowLightCount; ++index)
	{
		const FrameShadowPasses::ShadowLight& shadowLight = passes.shadowLights[index];
		if (shadowLight.lightIndex >= lights.size()) { continue; }
		const std::size_t viewCount = shadowLight.request.point ? PointShadowFaceCount : 1;

		bool touched = false;
		float bestScore = 0.0f;
		for (const AABB& receiver : furShadowReceivers)
		{
			bool touches = false;
			for (std::size_t face = 0; face < viewCount && !touches; ++face)
			{
				touches = !passes.locals[shadowLight.firstLocal + face].frustum.IsOutside(receiver);
			}
			if (!touches) { continue; }
			const float score = ScoreLightAt(lights[shadowLight.lightIndex].data, receiver.GetCenter());
			bestScore = touched ? (std::max)(bestScore, score) : score;
			touched = true;
		}
		if (!touched) { continue; }
		const bool kept = std::ranges::find(furBodyShadowLights, lights[shadowLight.lightIndex].source) != furBodyShadowLights.end();
		candidates[candidateCount++] = { index, kept ? bestScore * FurLocalShadowKeepRatio : bestScore };
	}
	std::sort(candidates.begin(), candidates.begin() + candidateCount, [](const Candidate& left, const Candidate& right) { return left.score > right.score; });
	// 우대 판정을 마쳤으므로 이번 프레임에 칸을 받는 조명으로 다시 채운다.
	furBodyShadowLights.clear();

	Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[FurBodyShadowLayer];
	bool pointUsed = false;
	std::size_t usedSpotCount = 0;
	for (std::size_t order = 0; order < candidateCount; ++order)
	{
		const FrameShadowPasses::ShadowLight& shadowLight = passes.shadowLights[candidates[order].shadowLight];
		const bool isPoint = shadowLight.request.point;
		// 한 종류의 칸이 다 차도 다른 종류는 계속 고른다.
		if (isPoint ? pointUsed : usedSpotCount >= FurLocalSpotShadowTiles.size()) { continue; }
		const std::uint16_t tile = isPoint ? FurLocalPointShadowFirstTile : FurLocalSpotShadowTiles[usedSpotCount];

		// 같은 조명, 투영, 프리셋 안의 자리로 보내 털 프리셋에 복사된 기본 칸 자리를 몸통 칸으로 덮어쓴다.
		// 렌더러가 거절하면 털 프리셋 자리를 건드리지 않으므로 털은 기본 칸을 그대로 읽는다.
		Hakko::DataHub::RTB_SetShadowLocal request = shadowLight.request;
		request.presetSlot = FurBodyShadowPresetSlot;
		request.tile = tile;
		Hakko::DataHub::SendRTB(request, FurBodyShadowLayer);
		if (!target.actionLocalSDWs[tile].output.useDS) { continue; }

		if (isPoint) { pointUsed = true; }
		else { ++usedSpotCount; }
		furBodyShadowLights.push_back(lights[shadowLight.lightIndex].source);
		const std::size_t viewCount = isPoint ? PointShadowFaceCount : 1;
		for (std::size_t face = 0; face < viewCount; ++face)
		{
			passes.locals[shadowLight.firstLocal + face].furBodyTile = static_cast<std::uint16_t>(tile + face);
		}
	}
}

void RenderScene::PrepareLocalShadows(const CameraViewInfo& cameraViewInfo, const Frustum& cameraFrustum, const Hakko::DataHub::ShadowAtlas& localShadowAtlas, FrameShadowPasses& outPasses)
{
	constexpr std::uint8_t shadowLayer = 0;
	if (Hakko::DataHub::LayerList.empty()) { return; }

	// 프리셋 칸은 끄라는 요청 전까지 남으므로 지난 프레임이나 같은 레이어를 쓰던 다른 장면이 채운 칸을 먼저 비운다.
	for (std::uint8_t entry = 0; entry < RENDER_SHADOW_PRESET_LOCAL_MAX; ++entry)
	{
		Hakko::DataHub::RTB_SetShadowLocal clear{};
		clear.enable = false;
		clear.tile = SpotShadowTiles[entry];
		clear.presetSlot = LocalShadowPresetSlot;
		clear.entry = entry;
		Hakko::DataHub::SendRTB(clear, shadowLayer);
	}
	if (localShadowAtlas.size == 0) { return; }

	// 이번 프레임에 레이어 0 조명 슬롯에 꽂은 조명 중에서 고른다. 인덱스 i는 슬롯 i + 1이다.
	struct Candidate
	{
		std::size_t index;
		float score;
	};
	std::array<Candidate, RENDER_LIGHT_MAX - 1> candidates{};
	std::size_t candidateCount = 0;
	const std::vector<RenderSceneLocalLight>& lights = localLightsByLayer[shadowLayer].lights;
	for (std::size_t index = 0; index < lights.size() && candidateCount < candidates.size(); ++index)
	{
		const RenderSceneLocalLight& light = lights[index];
		const bool isShadowType = light.data.type == SpotLightType || light.data.type == PointLightType;
		if (!light.castShadow || !isShadowType || !(light.data.range > LocalShadowNearCm)) { continue; }

		const Vector3 position{ light.data.position.x, light.data.position.y, light.data.position.z };
		const Vector3 extent{ light.data.range, light.data.range, light.data.range };
		if (cameraFrustum.IsOutside(AABB{ position - extent, position + extent })) { continue; }

		candidates[candidateCount++] = { index, ScoreLightAt(light.data, cameraViewInfo.position) };
	}
	std::sort(candidates.begin(), candidates.begin() + candidateCount, [](const Candidate& left, const Candidate& right) { return left.score > right.score; });

	// 스팟과 점광을 한 순위로 보고 위에서부터 칸을 준다. 그 종류의 칸이 다 찼으면 다음 후보로 넘어간다.
	// 프리셋 칸(entry)은 조명마다 하나이고, 그리기 칸은 스팟 하나, 점광 6개다.
	std::size_t usedEntryCount = 0;
	std::size_t usedSpotCount = 0;
	std::size_t usedPointCount = 0;
	for (std::size_t order = 0; order < candidateCount && usedEntryCount < RENDER_SHADOW_PRESET_LOCAL_MAX; ++order)
	{
		const Hakko::DataHub::DataBox_RenderLight& light = lights[candidates[order].index].data;
		const Vector3 position{ light.position.x, light.position.y, light.position.z };
		const bool isPoint = light.type == PointLightType;
		if (isPoint ? usedPointCount >= PointShadowFirstTiles.size() : usedSpotCount >= SpotShadowTiles.size()) { continue; }

		Hakko::DataHub::RTB_SetShadowLocal request{};
		request.atlas = localShadowAtlas;
		request.lightSlot = static_cast<std::uint16_t>(candidates[order].index + 1);
		request.presetSlot = LocalShadowPresetSlot;
		request.entry = static_cast<std::uint8_t>(usedEntryCount);
		request.point = isPoint;

		Matrix4x4 lightViewProjection;
		Matrix4x4 pointProjection;
		if (isPoint)
		{
			// 점광은 6면이 함께 쓰는 투영만 넘긴다. 면 시점은 렌더러가 조명 위치로 만든다.
			pointProjection = Matrix4x4::CreatePerspectiveFieldOfView(90.0f + PointShadowFovMarginDegrees, 1.0f, LocalShadowNearCm, light.range);
			request.tile = PointShadowFirstTiles[usedPointCount];
			request.lightViewProj = ToShaderMatrix(pointProjection);
		}
		else
		{
			const Vector3 direction{ light.direction.x, light.direction.y, light.direction.z };
			const float lengthSquared = direction.Dot(direction);
			if (!(lengthSquared > 0.0f) || !std::isfinite(lengthSquared)) { continue; }

			// spotAngle은 원뿔 전체 각(라디안)이다. 가장자리가 잘리지 않게 조금 넓히고, 투영이 무너지지 않게 상한을 둔다.
			const float fovDegrees = (std::min)(Math::RadiansToDegrees(light.spotAngle) + SpotShadowFovMarginDegrees, SpotShadowMaxFovDegrees);
			const Matrix4x4 lightView = CreateLightViewMatrix(position, direction / std::sqrt(lengthSquared));
			lightViewProjection = lightView * Matrix4x4::CreatePerspectiveFieldOfView(fovDegrees, 1.0f, LocalShadowNearCm, light.range);
			request.tile = SpotShadowTiles[usedSpotCount];
			request.lightViewProj = ToShaderMatrix(lightViewProjection);
		}
		Hakko::DataHub::SendRTB(request, shadowLayer);

		// 렌더러가 요청을 거절하면(아틀라스 칸 검사 실패 등) 액션이 꺼져 있으므로 그 칸과 프리셋 칸을 다음 후보가 다시 쓴다.
		if (!Hakko::DataHub::LayerList[shadowLayer].actionLocalSDWs[request.tile].output.useDS) { continue; }
		++usedEntryCount;
		// 아래에서 시야를 덧붙이기 전의 개수가 이 조명 시야의 시작 위치다.
		outPasses.shadowLights[outPasses.shadowLightCount++] = { request, outPasses.localCount, candidates[order].index };
		if (isPoint)
		{
			++usedPointCount;
			for (std::size_t face = 0; face < PointShadowFaceCount; ++face)
			{
				// 시야 판정용 면 시점이다. 정사각 시야는 축 둘레로 90도씩 돌려도 같은 공간이라 렌더러의 up 벡터와 달라도 된다.
				const Matrix4x4 faceView = CreateLightViewMatrix(position, PointShadowFaceDirections[face]);
				const std::uint16_t faceTile = static_cast<std::uint16_t>(request.tile + face);
				outPasses.locals[outPasses.localCount++] = { faceTile, Frustum::FromViewProjection(faceView * pointProjection) };
			}
		}
		else
		{
			++usedSpotCount;
			outPasses.locals[outPasses.localCount++] = { request.tile, Frustum::FromViewProjection(lightViewProjection) };
		}
	}
}

bool RenderScene::PrepareLocalLights(const CameraViewInfo& cameraViewInfo, const Matrix4x4& viewMatrix, float aspectRatio, std::uint8_t layer)
{
	std::vector<RenderSceneLocalLight> lights;
	for (const LightComponent* component : lightComponents)
	{
		if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }

		Vector3 position;
		Hakko::DataHub::DataBox_RenderLight light{};
		if (const PointLightComponent* point = dynamic_cast<const PointLightComponent*>(component))
		{
			if (!point->GetLightPosition(position)) { continue; }
			light.type = PointLightType;
			light.range = point->GetRange();
		}
		else if (const SpotLightComponent* spot = dynamic_cast<const SpotLightComponent*>(component))
		{
			Vector3 direction;
			if (!spot->GetLightPose(position, direction)) { continue; }
			light.type = SpotLightType;
			light.range = spot->GetRange();
			light.direction = { direction.x, direction.y, direction.z };
			light.spotAngle = Math::DegreesToRadians(2.0f * spot->GetOuterConeAngleDegrees());
		}
		else
		{
			continue;
		}

		const Vector3 color = component->GetColor() * component->GetIntensity();
		light.position = { position.x, position.y, position.z };
		light.color = { color.x, color.y, color.z };
		lights.push_back({ light, component->CastsShadow(), component });
	}
	AppendParticleFlashLights(lights);
	SelectLocalLightsForView(lights, cameraViewInfo, viewMatrix, aspectRatio);

	RenderSceneLayerLightData& layerData = localLightsByLayer[layer];
	const Hakko::DataHub::RTB_SetLight emptySlot{};
	Hakko::DataHub::SendRTB(emptySlot, layer);
	for (std::size_t index = 0; index < layerData.ids.size(); ++index)
	{
		Hakko::DataHub::RTB_SetLight request{};
		request.slot = static_cast<std::uint16_t>(index + 1);
		if (index < lights.size())
		{
			Hakko::DataHub::DataBoxID& id = layerData.ids[index];
			if (id == 0)
			{
				id = Hakko::DataHub::AddDataBox(lights[index].data);
				if (id == 0) { return false; }
			}
			else if (!Hakko::DataHub::UpdateDataBox(id, lights[index].data))
			{
				return false;
			}

			request.light = id;
		}
		Hakko::DataHub::SendRTB(request, layer);
	}

	// 물체마다 조명 후보를 빠르게 찾도록 같은 조명으로 격자를 만든다. 범위는 FillAffectLights의 거리 검사와 같은 값이다.
	std::vector<LightSphere> spheres;
	spheres.reserve(lights.size());
	for (const RenderSceneLocalLight& light : lights)
	{
		spheres.push_back({ { light.data.position.x, light.data.position.y, light.data.position.z }, LightTestRange(light.data) });
	}
	layerData.grid.Build(spheres);
	layerData.lights = std::move(lights);
	return true;
}

void RenderScene::AppendParticleFlashLights(std::vector<RenderSceneLocalLight>& lights) const
{
	for (const ParticleSystemComponent* component : particleSystemComponents)
	{
		const auto found = particleBuffers.find(component);
		// 꺼진 객체는 PrepareParticleBuffers가 항목을 지웠다. 숨긴 객체의 방출기는 번쩍임 조명도 내지 않는다.
		if (found == particleBuffers.end() || !found->second.secondsSinceLastBurst.has_value() || !component->IsOwnerVisible()) { continue; }

		const ParticleSettings& settings = component->GetEffect()->settings;
		if (settings.emitMode != ParticleEmitMode::Burst || !(settings.flashIntensity > 0.0f)) { continue; }

		// Burst 순간 1에서 flashDuration 뒤 0이 된다. 길이가 0이면 Burst 프레임에만 켠다.
		const float since = *found->second.secondsSinceLastBurst;
		const float fade = settings.flashDuration > 0.0f ? 1.0f - since / settings.flashDuration : (since == 0.0f ? 1.0f : 0.0f);
		if (!(fade > 0.0f)) { continue; }

		const TransformComponent& transform = component->GetGameObject()->GetTransformComponent();

		const Vector3 position = transform.GetWorldPosition();
		const float intensity = settings.flashIntensity * (found->second.lastBurstStrong ? settings.strongFlashMultiplier : 1.0f);
		const Vector3 color = settings.flashColor * (intensity * fade);
		Hakko::DataHub::DataBox_RenderLight light{};
		light.type = PointLightType;
		light.range = settings.flashRange;
		light.position = { position.x, position.y, position.z };
		light.color = { color.x, color.y, color.z };
		lights.push_back({ light, false });
	}
}

bool RenderScene::PrepareDrawRequests(const SceneView& view, const Matrix4x4& viewMatrix, const Frustum& cameraFrustum, const FrameShadowPasses& shadowPasses, float furDeltaSeconds, PreComputeSlotAllocator& computeSlots, std::uint8_t layer)
{
	// 외곽선 마스크 요청은 메인 요청의 객체 데이터와 뼈 행렬을 그대로 써야 하므로 메인 요청을 제출할 때 함께 보낸다.
	MeshOutlineColorIds outlineColorIds;
	const auto addOutline = [this, &outlineColorIds](const StaticMeshComponent* component, const Vector3& color)
	{
		const Hakko::DataHub::DataBoxID colorId = FindOrAddDebugColorId(color);
		if (colorId == 0)
		{
			// 외곽선 표시가 실패해도 장면은 그린다.
			Log::Write(LogLevel::Warning, "RenderScene", "Failed to register debug outline color");
			return;
		}

		// 같은 컴포넌트가 여러 번 오면 마지막 색을 쓴다.
		outlineColorIds.insert_or_assign(component, colorId);
	};

	// 메시에 지정된 외곽선을 먼저 넣고, 뷰포트가 넣은 외곽선이 같은 메시를 덮어쓰게 한다.
	for (const MeshRenderRecord& record : meshRecords)
	{
		if (const std::optional<Vector3>& color = record.component->GetOutlineColor()) { addOutline(record.component, *color); }
	}
	for (const DebugDrawList::MeshOutline& outline : view.debugDraws.meshOutlines)
	{
		if (outline.component != nullptr) { addOutline(outline.component, outline.color); }
	}

	// 외곽선 설정은 레이어에 남으므로 매 프레임 보낸다. 외곽선이 없으면 마스크 그리기와 덧그리기를 끈다.
	Hakko::DataHub::RTB_SetDebugHighlight highlight{};
	highlight.enable = !outlineColorIds.empty();
	Hakko::DataHub::SendRTB(highlight, layer);

	// 외곽선 깊이 검사. RTB_SetDebugHighlight에 칸이 없어서 마스크 액션의 입출력을 직접 바꾼다. 레이어에 남으므로 매 프레임 넣는다.
	// 게임 카메라 시점(usesDisplayGamma: 게임 창, 에디터 Play 게임 창, 장면 캡처)만 가려지게 하고, 에디터 카메라와 미리보기는 지금처럼 비쳐 보이게 둔다.
	// 켜면 Debug의 DS(장면 깊이)를 읽기 전용으로 이어받는다. 채우기 설정이 LESS_EQUAL이라 가려진 곳은 마스크에 안 그려진다.
	// 끄면 렌더러 기본값(DS 없음, 가려져도 그림)으로 되돌린다.
	if (layer < Hakko::DataHub::LayerList.size())
	{
		const bool depthTest = view.usesDisplayGamma;
		Hakko::DataHub::RTB_ActionDraw& mask = Hakko::DataHub::LayerList[layer].actionDebugMask;
		mask.inputs[0].DSInputType = depthTest ? Hakko::DataHub::Action_InputType_NoConvert : Hakko::DataHub::Action_Input_OrderOnly;
		mask.output.useDS = depthTest;
		mask.output.depthOpt = depthTest ? Hakko::DataHub::Action_Output_DepthOption_ForceDepthRead : Hakko::DataHub::Action_Output_DepthOption_ByDepthUsage;
	}

	// 언릿은 그림자를 쓰지 않으므로 그림자 요청을 보내지 않는다. 그림자 맵 준비는 Lit과 같게 두어 비어 있게 한다.
	const bool isUnlit = view.viewMode == SceneViewMode::Unlit;
	// 털 셸에 넘길 보기 비트다. 마스크 보기가 언릿보다 먼저다.
	const std::uint32_t furViewFlags = (view.showFurMask ? FurFlag_ShowMask : 0U) | (isUnlit ? FurFlag_Unlit : 0U);

	// 이번 호출에서 계산한 뼈 행렬과 올린 DataBox다. 키가 같은 스킨 연결(예: 한 모델의 여러 메시 파트)은 계산과 복사 없이 이 결과를 같이 쓴다.
	// 시야 판정에도 행렬이 필요해 화면 밖 연결도 행렬은 구하며, DataBox는 처음 그리는 연결이 자기 것에 올린다.
	// 호출마다 비우므로, 먼저 계산한 연결이 사라지면 다음 호출에서 남은 연결이 자기 DataBox로 계산한다.
	std::unordered_map<SharedBoneKey, SharedBonePose, SharedBoneKeyHash> sharedBonePoses;

	for (MeshRenderRecord& record : meshRecords)
	{
		const StaticMeshComponent* component = record.component;
		// 요청이 지정한 객체는 그리지 않는다. 그림자와 외곽선도 이 요청을 따라가므로 함께 빠진다.
		if (view.hiddenGameObjects.contains(component->GetGameObject()) || !component->IsOwnerVisible()) { continue; }

		const std::shared_ptr<const StaticMesh>& mesh = component->GetStaticMesh();
		if (!IsAssetUsable(mesh)) { continue; }

		const TransformComponent& transform = component->GetGameObject()->GetTransformComponent();

		const Matrix4x4 worldMatrix = transform.GetWorldMatrix();
		// HakkoResources::PrepareStaticMesh와 같은 기준이다. 스킨 정점으로 등록한 메시는 스킨용 설정과 뼈 행렬로 그린다.
		const bool isSkinned = !mesh->skinWeights.empty();
		const bool hasFur = !record.furEntries.empty();

		// 메시 에셋마다 한 번 계산해 둔 로컬 경계 상자다. 시야 판정, 조명 선택, 투명 정렬이 함께 쓴다.
		// 스킨 메시는 아래에서 이번 포즈의 상자로 바꾼다.
		const auto bounds = meshBounds.try_emplace(mesh->GetInstanceID());
		if (bounds.second)
		{
			bounds.first->second = mesh->CalculateLocalBounds();
		}
		AABB localBounds = bounds.first->second;

		// 스킨 메시는 판정 전에 이번 포즈를 구한다. 같은 키의 연결이 이번 호출에서 먼저 구했으면 그 포즈를 같이 쓴다.
		// 포즈가 없으면(SkinComponent가 없거나 계산할 수 없으면) 원래 모양으로 그리므로 원래 상자를 그대로 쓴다.
		SharedBonePose* pose = nullptr;
		bool hasSkinBounds = true;
		if (isSkinned)
		{
			const SkinComponent* skin = component->GetGameObject()->GetComponent<SkinComponent>();
			Matrix4x4 meshModelInverse;
			if (skin != nullptr && skin->CalculateMeshModelInverse(meshModelInverse))
			{
				// CalculateMeshModelInverse가 true면 노드 번호와 스킨 번호가 유효하다.
				const Model& model = *skin->GetModel();
				const SharedBoneKey key{ &model, *model.sceneNodes[skin->GetNodeIndex()].skin, skin->GetAnimation(), meshModelInverse };
				const auto [shared, isNew] = sharedBonePoses.try_emplace(key);
				if (isNew) { shared->second.isCalculated = skin->CalculateBoneMatrices(meshModelInverse, shared->second.matrices); }
				if (shared->second.isCalculated) { pose = &shared->second; }
			}

			if (pose != nullptr)
			{
				// 휜 정점은 뼈마다 옮긴 점을 가중치(0 이상, 합 1)로 섞은 점이라, 뼈별 정점 상자를 그 뼈 행렬로 옮긴 상자들의 합 안에 든다.
				const auto jointBounds = meshJointBounds.try_emplace(mesh->GetInstanceID());
				if (jointBounds.second) { jointBounds.first->second = mesh->CalculateJointBounds(); }

				bool isFirst = true;
				for (const StaticMeshJointBounds& joint : jointBounds.first->second)
				{
					// 스킨과 맞지 않는 메시라 뼈 행렬이 없으면 상자를 알 수 없으므로 판정하지 않고 그린다.
					if (joint.joint >= pose->matrices.size())
					{
						hasSkinBounds = false;
						break;
					}

					const AABB moved = joint.bounds.Transformed(pose->matrices[joint.joint]);
					if (isFirst)
					{
						localBounds = moved;
						isFirst = false;
						continue;
					}
					localBounds.minimum.x = (std::min)(localBounds.minimum.x, moved.minimum.x);
					localBounds.minimum.y = (std::min)(localBounds.minimum.y, moved.minimum.y);
					localBounds.minimum.z = (std::min)(localBounds.minimum.z, moved.minimum.z);
					localBounds.maximum.x = (std::max)(localBounds.maximum.x, moved.maximum.x);
					localBounds.maximum.y = (std::max)(localBounds.maximum.y, moved.maximum.y);
					localBounds.maximum.z = (std::max)(localBounds.maximum.z, moved.maximum.z);
				}
			}
		}
		const AABB worldBounds = localBounds.Transformed(worldMatrix);

		// 털은 털끝이 정점 상자 밖으로 나가고 털 계산이 따로 돌아 시야 판정을 하지 않는다.
		const bool canCull = hasSkinBounds && !hasFur;
		const bool drawCamera = !canCull || !cameraFrustum.IsOutside(worldBounds);
		// 컴포넌트가 그림자를 드리울 때 방향광과, 경계 상자가 시야에 닿는 로컬 조명 칸에 그림자 요청을 보낸다.
		// 해 그림자 캐스케이드도 같은 방식으로 경계 상자가 캐스케이드 조명 시야에 닿는 장에만 보낸다.
		// 털과 상자를 알 수 없는 스킨은 카메라 판정과 같은 이유로 조명 시야 판정 없이 모든 칸과 모든 캐스케이드에 보낸다.
		ShadowCasterTargets shadowTargets;
		if (component->CastsShadow() && !isUnlit)
		{
			for (std::uint8_t cascade = 0; cascade < shadowPasses.cascadeCount; ++cascade)
			{
				if (canCull && shadowPasses.cascadeFrustums[cascade].IsOutside(worldBounds)) { continue; }
				shadowTargets.cascades[shadowTargets.cascadeCount++] = cascade;
			}
			for (std::size_t index = 0; index < shadowPasses.localCount; ++index)
			{
				const FrameShadowPasses::Local& local = shadowPasses.locals[index];
				if (canCull && local.frustum.IsOutside(worldBounds)) { continue; }
				shadowTargets.localTiles[shadowTargets.localCount++] = local.tile;
				// 털 몸통 칸은 같은 조명과 시야라 시야 판정 결과도 같다.
				if (local.furBodyTile != NoShadowTile) { shadowTargets.furBodyLocalTiles[shadowTargets.furBodyLocalCount++] = local.furBodyTile; }
			}
		}
		// 몸통 그림자 맵은 해 시점이라 방향광 그림자가 있을 때만(furBodySun) 넣는다. 캐스케이드와 따로 80 m 영역을 그리므로 캐스케이드 판정과 상관없이 그림자를 드리우는 물체를 모두 넣는다.
		const bool castBodyShadow = component->CastsShadow() && !isUnlit && shadowPasses.furBodySun;
		const bool castShadow = shadowTargets.Any() || castBodyShadow;
		if (!drawCamera && !castShadow) { continue; }

		const std::string& path = mesh->GetPath();
		// PrepareStaticMeshResources가 같은 프레임에 이 메시로 받아 둔 ID다.
		if (record.meshId == 0 || record.meshIdInstanceID != mesh->GetInstanceID())
		{
			Log::Write(LogLevel::Error, "RenderScene", "Static mesh is not registered: " + path);
			ClearDrawRequests(layer);
			return false;
		}
		const Hakko::DataHub::MeshID meshId = record.meshId;

		const DirectX::XMMATRIX shaderWorldMatrix = ToShaderMatrix(worldMatrix);

		// 0은 뼈 행렬 없음이다. 스킨 메시가 아니면 그대로 둔다. 뼈 행렬은 섹션이 나뉘어도 컴포넌트에 하나이고,
		// 같은 포즈를 쓰는 다른 컴포넌트가 이번 호출에서 먼저 올렸으면 그 DataBox를 같이 쓴다.
		Hakko::DataHub::DataBoxID boneDataId = 0;
		if (isSkinned)
		{
			if (pose != nullptr) { boneDataId = pose->dataId; }

			if (boneDataId == 0)
			{
				// 기본은 단위 행렬이라 SkinComponent가 없거나 계산할 수 없으면 메시를 원래 모양으로 그린다.
				Hakko::DataHub::DataBox_Render3DOptional boneData = CreateIdentityBoneData();
				if (pose != nullptr)
				{
					// 셰이더의 뼈 행렬 배열보다 뼈가 많으면 정점이 배열 밖을 읽는다.
					if (pose->matrices.size() > SKIN_BONE_MAX)
					{
						Log::Write(LogLevel::Error, "RenderScene", "Skinned mesh has more joints than the renderer supports: " + path);
						ClearDrawRequests(layer);
						return false;
					}

					for (std::size_t i = 0; i < pose->matrices.size(); ++i)
					{
						boneData.boneTransforms[i] = ToShaderMatrix(pose->matrices[i]);
					}
				}

				// 객체 데이터처럼 처음에는 넣어 ID를 받아 두고, 이후 프레임에는 내용만 바꾼다.
				if (record.boneDataId == 0)
				{
					record.boneDataId = Hakko::DataHub::AddDataBox(boneData);
					if (record.boneDataId == 0)
					{
						Log::Write(LogLevel::Error, "RenderScene", "Failed to register skinned mesh bone data");
						ClearDrawRequests(layer);
						return false;
					}
				}
				else if (!Hakko::DataHub::UpdateDataBox(record.boneDataId, boneData))
				{
					Log::Write(LogLevel::Error, "RenderScene", "Failed to update skinned mesh bone data");
					ClearDrawRequests(layer);
					return false;
				}

				boneDataId = record.boneDataId;
				// 단위 행렬로 대신 그린 결과는 같이 쓰지 않는다.
				if (pose != nullptr) { pose->dataId = boneDataId; }
			}
		}

		// 조명 선택은 메시 전체 경계 상자 기준이라 섹션마다 같다. 필요한 섹션이 처음 나올 때 한 번 계산한다.
		const bool isForward = Hakko::DataHub::LayerList[layer].pipelineType == Hakko::DataHub::Layer_PipelineType_Forward;
		bool hasObjectLights = false;
		const Vector3 localBoundsCenter = localBounds.GetCenter();
		std::uint32_t affectLights[std::extent_v<decltype(Hakko::DataHub::DataBox_Render3DGeneral::affectLights)>] = {};

		// 이 컴포넌트의 털 묶음과 이번 레이어에서 정한 그리는 방식이다. 순서가 같다.
		std::vector<FurBufferEntry>* furEntries = hasFur ? &record.furEntries : nullptr;
		std::vector<FurDrawState> furDrawStates(furEntries != nullptr ? furEntries->size() : 0, FurDrawState::Undecided);
		// 몸통 자기 그림자를 고른 털 컴포넌트는 털이 아닌 섹션까지 모든 섹션이 털 프리셋을 읽는다(뷰어처럼 모델 단위).
		const std::uint32_t shadowPreset = shadowPasses.furPreset && furEntries != nullptr && HasFurBodySelfShadow(*furEntries) ? FurBodyShadowPresetSlot : 0U;

		// 섹션마다 재질이 다르므로 객체 데이터(재질 색과 수치)도 섹션마다 하나다. 번호는 섹션 번호다.
		// 섹션을 건너뛰어도 칸이 어긋나지 않게 미리 늘려 둔다. 0은 아직 ID를 받지 않은 칸이다.
		std::vector<Hakko::DataHub::DataBoxID>& objectDataIds = record.objectDataIdsByLayer[layer];
		if (objectDataIds.size() < mesh->GetSectionCount()) { objectDataIds.resize(mesh->GetSectionCount(), 0); }
		for (std::size_t sectionIndex = 0; sectionIndex < mesh->GetSectionCount(); ++sectionIndex)
		{
			const StaticMeshSection section = mesh->GetSection(sectionIndex);
			const std::shared_ptr<const Material>& material = component->GetActiveMaterial(section.materialIndex);
			const bool isBlended = material != nullptr && material->parameters.UsesAlphaBlend();
			// 투명 섹션은 그림자를 만들지 않는다. 화면 밖이면서 그림자도 필요 없는 섹션은 데이터도 준비하지 않는다.
			const bool drawSectionShadow = castShadow && !isBlended;
			if (!drawCamera && !drawSectionShadow) { continue; }

			Hakko::DataHub::DataBox_Render3DGeneral objectData{};
			objectData.worldMat = shaderWorldMatrix;
			// 재질 미지정 시에도 객체 데이터에는 유효한 수치를 채운다.
			// 정상 표면과 오류용 표면의 구분은 텍스처 조합에서 처리한다.
			objectData.blendColor = { 1.0f, 1.0f, 1.0f, 1.0f };
			objectData.roughness = 0.5f;
			objectData.metalic = 0.0f;
			objectData.shadowPreset = shadowPreset;

			// 그림자만 보내는 섹션은 조명 목록을 쓰지 않는다.
			if (drawCamera && (isBlended || isForward))
			{
				if (!hasObjectLights)
				{
					FillAffectLights(localLightsByLayer[layer], worldBounds, affectLights);
					hasObjectLights = true;
				}
				std::copy(std::begin(affectLights), std::end(affectLights), std::begin(objectData.affectLights));
			}

			Hakko::DataHub::TexPropID texturePropID = 0;
			if (!HakkoResources::PrepareTextureProp(material.get(), texturePropID))
			{
				ClearDrawRequests(layer);
				return false;
			}

			if (material != nullptr)
			{
				const MaterialParameters& parameters = material->parameters;
				const Vector3& color = parameters.baseColor;

				objectData.blendColor = { color.x, color.y, color.z, isBlended ? parameters.baseColorAlpha : 1.0f };
				objectData.roughness = parameters.roughness;
				objectData.metalic = parameters.metallic;
				// 발광 칸이 비면 흰색이 들어가므로, 발광이 없는 재질은 세기 0으로 빛나지 않는다.
				objectData.emissionScale = parameters.emissiveStrength;
			}

			// 처음 그리는 섹션은 넣어 ID를 받아 두고, 이후 프레임에는 내용만 바꾼다.
			// 메시를 바꿔 섹션이 줄어도 남는 ID는 지우지 않고 다시 늘어날 때 쓴다. 컴포넌트를 제거할 때 모두 지운다.
			Hakko::DataHub::DataBoxID& objectDataId = objectDataIds[sectionIndex];
			if (objectDataId == 0)
			{
				objectDataId = Hakko::DataHub::AddDataBox(objectData);
				if (objectDataId == 0)
				{
					Log::Write(LogLevel::Error, "RenderScene", "Failed to register static mesh object data");
					ClearDrawRequests(layer);
					return false;
				}
			}
			else if (!Hakko::DataHub::UpdateDataBox(objectDataId, objectData))
			{
				Log::Write(LogLevel::Error, "RenderScene", "Failed to update static mesh object data");
				ClearDrawRequests(layer);
				return false;
			}

			// 털 섹션은 묶음의 첫 섹션에서 털로 그릴지 정한다. 털로 그렸으면 일반 요청, 그림자와 외곽선을 보내지 않는다.
			if (furEntries != nullptr)
			{
				const auto furEntry = std::ranges::find_if(*furEntries, [sectionIndex](const FurBufferEntry& entry) { return std::ranges::binary_search(entry.sectionIndices, sectionIndex); });
				if (furEntry != furEntries->end())
				{
					FurDrawState& state = furDrawStates[static_cast<std::size_t>(furEntry - furEntries->begin())];
					if (state == FurDrawState::Undecided)
					{
						state = PrepareFurDraw(*furEntry, objectDataId, boneDataId, shaderWorldMatrix, furDeltaSeconds, shadowTargets, castBodyShadow, furViewFlags, computeSlots, layer) ? FurDrawState::Shell : FurDrawState::Fallback;
						if (state == FurDrawState::Shell)
						{
							// 외곽선은 털끝이 아니라 피부 윤곽이다. 털 계산이 스키닝한 일반 결과 메시라 정적 정점용 채우기로 그린다.
							Hakko::DataHub::RTB_DrawOPQ outlineRequest{};
							outlineRequest.meshId = FurRendering::FindPlainMeshId(furEntry->buffers);
							outlineRequest.subMeshId = 0;
							outlineRequest.generalId = objectDataId;
							if (outlineRequest.meshId != 0) { SendMeshOutline(outlineRequest, false, component, outlineColorIds, layer); }
						}
					}
					if (state == FurDrawState::Shell) { continue; }
				}
			}

			// 언릿은 셰이더를 직접 지정하지 않은 재질(DefaultLit, Toon)을 언릿 셰이더로 그린다. 툰 값 상자는 만들지 않는다.
			// Toon 재질은 툰 값 상자를 칸 FurParamsSlot에 꽂아 그린다. 준비에 실패하면 0이며 아래에서 기본 재질로 그린다.
			Hakko::DataHub::DrawPropID drawPropID = 0;
			Hakko::DataHub::DataBoxID toonParamsId = 0;
			const bool useUnlit = isUnlit && (material == nullptr || material->parameters.pixelShaderPath.empty());
			if (useUnlit)
			{
				// 실패 이유는 PrepareUnlitDrawProp이 먼저 남긴다.
				if (!HakkoResources::PrepareUnlitDrawProp(isBlended, isSkinned, drawPropID))
				{
					ClearDrawRequests(layer);
					return false;
				}
			}
			else
			{
				if (material != nullptr && material->parameters.shadingModel == MaterialShadingModel::Toon)
				{
					toonParamsId = PrepareToonDraw(record.toonParamsIds, sectionIndex, mesh->GetSectionCount(), material->parameters.toon, isSkinned, drawPropID);
				}
				// 실패 이유는 PrepareMaterialDrawProp이 먼저 남긴다.
				if (toonParamsId == 0 && !HakkoResources::PrepareMaterialDrawProp(material.get(), isSkinned, drawPropID))
				{
					ClearDrawRequests(layer);
					return false;
				}
			}

			// 렌더러의 서브메시 번호가 섹션 번호다(HakkoResources::PrepareStaticMesh).
			const Hakko::DataHub::SubMeshID subMeshId = static_cast<Hakko::DataHub::SubMeshID>(sectionIndex);
			if (isBlended)
			{
				// 투명 섹션은 drawCamera가 참일 때만 여기까지 온다.
				Hakko::DataHub::RTB_DrawTP request{};
				request.drawProp = drawPropID;
				request.depth = CalculateTranslucentDepth(localBoundsCenter, worldMatrix, viewMatrix, view.camera.nearClipDistance, view.camera.farClipDistance);
				request.texProp = texturePropID;
				request.meshId = meshId;
				request.subMeshId = subMeshId;
				request.generalId = objectDataId;
				request.optionalId = boneDataId;
				Hakko::DataHub::SendRTB(request, layer);
				SendMeshOutline(request, isSkinned, component, outlineColorIds, layer);
			}
			else
			{
				Hakko::DataHub::RTB_DrawOPQ request{};
				request.drawProp = drawPropID;
				request.texProp = texturePropID;
				request.meshId = meshId;
				request.subMeshId = subMeshId;
				request.generalId = objectDataId;
				request.optionalId = boneDataId;
				if (drawCamera)
				{
					if (toonParamsId != 0) { FurRendering::SendPlainToonDraw(request, toonParamsId, layer); }
					else { Hakko::DataHub::SendRTB(request, layer); }
					SendMeshOutline(request, isSkinned, component, outlineColorIds, layer);
				}

				// 그림자 요청은 메인 요청의 필드를 복사하므로 메인 요청을 보내지 않아도 만들 수 있다.
				if (drawSectionShadow)
				{
					// 직접 만든 그리기 설정에는 짝이 되는 그림자 설정이 없어서 정점 종류에 맞는 기본 그림자 설정을 넘긴다.
					const Hakko::DataHub::DrawPropID shadowDrawPropID = isSkinned ? RESERVED_DRAWPROP_SHADOW_SKINNED_ID : RESERVED_DRAWPROP_SHADOW_ID;
					const Hakko::DataHub::RTB_DrawSDW shadowRequest = Hakko::DataHub::MakeShadowRequest(request, shadowDrawPropID);
					SendShadowRequest(shadowRequest, shadowTargets, layer);
					if (castBodyShadow) { Hakko::DataHub::SendRTB(shadowRequest, Hakko::DataHub::LayerList[layer].actionLocalSDWs[FurBodyShadowTile]); }
				}
			}
		}
	}

	return true;
}

void RenderScene::ReleaseLightData()
{
	for (std::size_t layer = 0; layer < localLightsByLayer.size(); ++layer)
	{
		RenderSceneLayerLightData& layerData = localLightsByLayer[layer];
		for (std::size_t index = 0; index < layerData.ids.size(); ++index)
		{
			Hakko::DataHub::DataBoxID& id = layerData.ids[index];
			if (id == 0) { continue; }

			const std::size_t slot = index + 1;
			// 다른 장면이 레이어를 다시 사용했으면 그 장면의 슬롯 연결은 유지한다.
			if (layer < Hakko::DataHub::LayerList.size() && Hakko::DataHub::LayerList[layer].lights[slot] == id)
			{
				Hakko::DataHub::RTB_SetLight request{};
				request.slot = static_cast<std::uint16_t>(slot);
				Hakko::DataHub::SendRTB(request, static_cast<std::uint8_t>(layer));
			}
			Hakko::DataHub::RemoveDataBox(Hakko::DataHub::DataBoxType_DtB_Light, id);
			id = 0;
		}
		layerData.lights.clear();
		// 빈 조명으로 다시 만들어 격자가 지운 조명 번호를 돌려주지 않게 한다.
		layerData.grid.Build({});
	}

	if (furBodyShadowPresetId != 0)
	{
		// 다른 장면이 레이어 0의 칸을 다시 꽂았으면 그 연결은 유지한다.
		if (!Hakko::DataHub::LayerList.empty() && Hakko::DataHub::LayerList[0].shadowPresets[FurBodyShadowPresetSlot] == furBodyShadowPresetId)
		{
			Hakko::DataHub::RTB_SetShadowPreset request{};
			request.shadowPreset = 0;
			request.slot = FurBodyShadowPresetSlot;
			Hakko::DataHub::SendRTB(request, FurBodyShadowLayer);
		}
		Hakko::DataHub::RemoveDataBox(Hakko::DataHub::DataBoxType_DtB_ShadowPreset, furBodyShadowPresetId);
		furBodyShadowPresetId = 0;
	}
}

void RenderScene::ClearObjectDataIds()
{
	// DataHub 종료가 실제 데이터를 정리하므로 반납하지 않고 ID만 잊는다. 컴포넌트는 소멸할 때 기록을 지운다.
	for (MeshRenderRecord& record : meshRecords)
	{
		for (std::vector<Hakko::DataHub::DataBoxID>& objectDataIds : record.objectDataIdsByLayer) { objectDataIds.clear(); }
		record.boneDataId = 0;
		record.toonParamsIds.clear();
		record.furEntries.clear();
	}
	particleBuffers.clear();
	meshBounds.clear();
	meshJointBounds.clear();
	debugColorIds.clear();
}

Hakko::DataHub::DataBoxID RenderScene::FindOrAddDebugColorId(const Vector3& color)
{
	for (const std::pair<Vector3, Hakko::DataHub::DataBoxID>& entry : debugColorIds)
	{
		const Vector3& cached = entry.first;
		if (cached.x == color.x && cached.y == color.y && cached.z == color.z) { return entry.second; }
	}

	Hakko::DataHub::DtB_DebugColor colorData{};
	colorData.color = { color.x, color.y, color.z, 1.0f };
	const Hakko::DataHub::DataBoxID colorId = Hakko::DataHub::AddDataBox(colorData);
	if (colorId == 0) { return 0; }

	debugColorIds.emplace_back(color, colorId);
	return colorId;
}
