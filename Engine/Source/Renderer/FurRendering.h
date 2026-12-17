#pragma once

#include "DataHub_Types.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

class StaticMesh;
struct FurMaterialParameters;
struct ToonShadeParameters;

namespace Hakko::DataHub
{
	struct RenderTransferBox_ActionDraw;
	struct RenderTransferBox_DrawRequestOpaque;
}

// 털 셰이더(Engine/Content/Shaders/Fur/fur.hlsli)의 FUR_PARAMS와 같은 배치다. 필드 이름과 순서를 셰이더와 맞춘다.
// 털 재질 하나에 하나이며, 셸 VS와 PS가 그리기 데이터 칸 FurRendering::FurParamsSlot에서 읽는다.
struct alignas(256) DtB_Fur : Hakko::DataHub::DataBox_Custom
{
	float length;
	std::uint32_t shellCount;
	float densityU;
	float densityV;
	float thickness;
	float minLength;
	float rootDarkness;
	float bendCurve;
	DirectX::XMFLOAT3 rootColor;
	float body;
	DirectX::XMFLOAT3 tipColor;
	float tipSharp;
	float scatter;
	float colorJitter;
	float fineDensity;
	float fineVariation;
	// FurFlag 비트 조합이다.
	std::uint32_t flags;
	// 조명 방식 Lit만 읽는다.
	float wrap;
	float pad0;
	float pad1;
	// 여기부터 툰 명암 값이며 조명 방식 Toon만 읽는다.
	DirectX::XMFLOAT3 shadeColor;
	float shadeStrength;
	float shadeThreshold;
	float shadeSoftness;
	float shadeJitter;
	float envAmount;
	float rimStrength;
	float rimPower;
	float backStrength;
	float backPower;
	// 툰 조명에서 털 마스크가 비는 맨살 자리의 하이라이트와 금속 반사 세기다. 털에는 쓰지 않는다.
	float specStrength;
	// 조명과 환경광이 없어도 더해지는 바닥 밝기다. 털과 맨살 자리의 환경광과 가장자리 빛에 같이 더한다.
	float ambient;
	float pad3;
	float pad4;
};

// DtB_Fur::flags 비트다. 값은 fur.hlsli의 FUR_FLAG_*와 같다.
enum FurFlag : std::uint32_t
{
	// 털 마스크(texProp 칸 3)를 읽는다. 꺼지면 전부 털이고 길이 배율은 1이다.
	FurFlag_UseMap = 1,
	// 털 색에 베이스 컬러(texProp 칸 0)를 곱한다. 꺼지면 털 색은 틴트만이다.
	FurFlag_TexBlend = 2,
	// 확인용: 조명 없이 마스크 값을 그대로 출력한다.
	FurFlag_ShowMask = 4,
	// 언릿 뷰 모드: 조명, 그림자, 뿌리 그늘 없이 털 색과 민둥 자리 기본 색만 출력한다. ShowMask가 먼저다.
	FurFlag_Unlit = 8
};

// 털 셰이더의 FUR_SIM_PARAMS와 같은 배치다. 털 버퍼 하나에 하나이며 털 컴퓨트만 읽는다.
// length는 그 버퍼를 그리는 DtB_Fur::length와 같아야 털끝이 셸 길이와 맞는다.
struct alignas(256) DtB_FurSim : Hakko::DataHub::DataBox_Custom
{
	float length;
	float stiffness;
	float damping;
	// 초 단위다. 0이면 시뮬레이션 없이 스키닝만 한다.
	float dt;
	DirectX::XMFLOAT3 gravity;
	std::uint32_t vertexCount;
	DirectX::XMFLOAT3 comb;
	// 0이 아니면 털끝을 지금 정점 위치로 되돌린다.
	std::uint32_t reset;
};

/** 셸 퍼(Shell Fur) 렌더러 자원의 등록이다. 등록 결과는 렌더러에 이름으로 다시 묻는다(GetDrawPropId, GetShaderId). */
namespace FurRendering
{
	// 털 셰이더의 OBJECT_CB(2)다. 렌더러 기본 그리기 액션은 칸 0(일반 데이터)과 1(뼈 데이터)만 쓴다.
	inline constexpr std::uint8_t FurParamsSlot = 2;

	inline constexpr const char* ShellDrawPropName = "Fur_Shell";
	inline constexpr const char* ShellToonDrawPropName = "Fur_Shell_Toon";
	inline constexpr const char* ShellShadowDrawPropName = "Fur_Shell_Shadow";
	inline constexpr const char* PlainToonDrawPropName = "Fur_PlainToon";
	inline constexpr const char* PlainToonSkinnedDrawPropName = "Fur_PlainToon_Skinned";

	/** 털 DataBox 타입을 등록한다. 렌더러 Init 전에 한 번 부른다. Init 뒤에 등록한 타입의 칸은 렌더러가 무시한다. */
	void RegisterDataBoxTypes();

	/**
	 * 털 셰이더 다섯 개, Toon 재질 셰이더(plainToon_PS)와 DrawProp 다섯 개를 등록한다. DataHub 초기화 뒤 메인 스레드에서 부른다.
	 * 실패하면 로그를 남기고 false를 반환한다. 털만 쓸 수 없게 되며, 이후 단계는 DrawProp이 없으면 털 없이 그린다.
	 */
	bool RegisterShaders();

	/** layer의 EarlyZ, GBuffer, OPQ와 그림자 액션에서 칸 FurParamsSlot을 DtB_Fur 타입으로 정한다. 레이어를 만들 때마다 부른다. */
	void ConfigureLayer(std::uint8_t layer);

	/** 털 버퍼 한 벌의 DataHub 이름과 크기다. */
	struct FurBuffers
	{
		// 버퍼와 연결 메시 이름의 앞부분이다. 원본은 뒤에 "_Source", 셸 결과는 "_Shell", 일반 결과는 "_Plain"을 붙인다.
		// 셸과 일반 결과는 같은 이름의 메시로도 연결된다.
		std::wstring name;
		// 모은 정점 수다. 털 컴퓨트가 이 수까지만 처리한다.
		std::uint32_t vertexCount = 0;
		// 컴퓨트 그룹 크기(64)의 배수로 올린 버퍼 칸 수다. 0이면 만들기에 실패해 DataHub에 아무것도 없다.
		std::uint32_t bufferCount = 0;
	};

	/**
	 * mesh의 sectionIndices 섹션이 쓰는 정점만 모아 번호를 다시 매기고, 원본, 셸 결과, 일반 결과 버퍼와 두 연결 메시를 만든 뒤 업로드 명령을 보낸다.
	 * 섹션들은 서브메시 하나로 합친다. name은 DataHub에서 겹치지 않아야 하며, 해제한 이름은 같은 프레임에 다시 쓸 수 없다.
	 * 실패하면 로그를 남기고 만든 것을 해제한 뒤 bufferCount 0을 반환한다. 할당 실패 예외는 전파한다.
	 */
	FurBuffers CreateFurBuffers(std::wstring name, const StaticMesh& mesh, std::span<const std::size_t> sectionIndices);

	/** bufferCount가 0이 아니면 연결 메시 두 개와 버퍼 세 개를 해제하고 해제 명령을 보낸다. 실제 해제는 같은 프레임의 렌더러 처리에서 일어난다. */
	void ReleaseFurBuffers(const FurBuffers& buffers);

	/**
	 * 털 값과 툰 명암 값을 셰이더 배치로 옮긴다. hasMask면 털 마스크(텍스처 칸 3)를 읽게 한다.
	 * viewFlags는 보기 비트(FurFlag_ShowMask, FurFlag_Unlit)이며 flags에 그대로 더한다.
	 */
	DtB_Fur MakeFurParams(const FurMaterialParameters& fur, const ToonShadeParameters& toon, bool hasMask, std::uint32_t viewFlags);

	/** 계산 값을 만든다. deltaSeconds(초)는 이번 계산에서 흐른 시간이고, reset이면 털끝을 쉬는 자리에 놓는다. */
	DtB_FurSim MakeFurSim(const FurMaterialParameters& fur, std::uint32_t vertexCount, float deltaSeconds, bool reset);

	/** 조명 방식에 맞는 셸 DrawProp ID를 반환한다. 등록에 실패했으면 0이다. */
	Hakko::DataHub::DrawPropID FindShellDrawProp(bool useToon);

	/**
	 * layer의 PreCompute 칸 slot에 buffers의 털 계산을 꽂는다. 원본을 읽어 셸과 일반 결과를 쓴다.
	 * generalId는 월드 행렬을 담은 객체 데이터, simId는 DtB_FurSim, boneId는 뼈 행렬(DataBox_Render3DOptional)이며 스킨 메시가 아니면 0이다.
	 * 버퍼를 찾지 못하면 칸을 끄고 false를 반환한다.
	 */
	bool SetCompute(const FurBuffers& buffers, std::uint8_t layer, std::uint8_t slot, Hakko::DataHub::DataBoxID generalId, Hakko::DataHub::DataBoxID simId, Hakko::DataHub::DataBoxID boneId);

	/** 셸 요청 하나에 필요한 값이다. */
	struct ShellDraw
	{
		// 월드 행렬과 조명을 담은 객체 데이터다.
		Hakko::DataHub::DataBoxID generalId = 0;
		// DtB_Fur이며 칸 FurParamsSlot에 들어간다.
		Hakko::DataHub::DataBoxID furParamsId = 0;
		// 칸 0은 베이스 컬러, 칸 3은 털 마스크다(HakkoResources::PrepareFurTextureProp).
		Hakko::DataHub::TexPropID texProp = 0;
		// FindShellDrawProp의 결과다.
		Hakko::DataHub::DrawPropID drawProp = 0;
		// 보낼 인스턴스 수 - 1이다. 인스턴스 0은 피부이고 1부터 털 겹이다.
		// 셸 그리기는 DtB_Fur::shellCount와 같아야 한다. 그림자에서 피부만 보낼 때는 0을 쓴다. 겹 높이는 셰이더가 DtB_Fur 값으로 계산한다.
		std::uint32_t shellCount = 0;
	};

	/** buffers의 셸 메시를 shellCount + 1개 인스턴스로 layer의 불투명 액션에 보낸다. 디퍼드는 GBuffer, 포워드는 EarlyZ와 OPQ다. 메시가 없으면 false다. */
	bool SendShellDraw(const FurBuffers& buffers, const ShellDraw& draw, std::uint8_t layer);

	/** buffers의 셸을 털 그림자 DrawProp으로 shadowAction에 보낸다. 털 겹까지 그림자에 들어간다. 메시나 DrawProp이 없으면 false다. */
	bool SendShellShadow(const FurBuffers& buffers, const ShellDraw& draw, Hakko::DataHub::RenderTransferBox_ActionDraw& shadowAction);

	/** Toon 재질용 DtB_Fur다. 툰 명암 값만 채우고 나머지는 0이다. plainToon_PS는 툰 값만 읽는다. */
	DtB_Fur MakePlainToonParams(const ToonShadeParameters& toon);

	/** Toon 재질의 그리기 설정이다. 정점 종류만 다르다. 등록에 실패했으면 0이다. */
	Hakko::DataHub::DrawPropID FindPlainToonDrawProp(bool isSkinned);

	/** opaque를 칸 FurParamsSlot에 toonParamsId를 꽂아 layer의 불투명 액션에 보낸다. 디퍼드는 GBuffer, 포워드는 EarlyZ와 OPQ다. 레이어가 없으면 false다. */
	bool SendPlainToonDraw(const Hakko::DataHub::RenderTransferBox_DrawRequestOpaque& opaque, Hakko::DataHub::DataBoxID toonParamsId, std::uint8_t layer);

	/** buffers의 일반 결과 메시 ID다. 털 계산이 스키닝만 한 털 섹션의 피부 표면이며 서브메시 0 하나다. 없으면 0이다. */
	Hakko::DataHub::MeshID FindPlainMeshId(const FurBuffers& buffers);
}
