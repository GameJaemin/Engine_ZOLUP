#pragma once

#include "Asset.h"
#include "Core/Math/Vector3.h"

#include <memory>
#include <string>
#include <utility>

class Texture2D;

/** 표면의 알파를 처리하는 방식이다. */
enum class MaterialAlphaMode
{
	Opaque,
	Blend
};

/** 표면을 그리는 셰이더 묶음이다. 모델마다 쓰는 값이 다르며, 재질 파일에는 그 모델이 쓰는 값만 적는다. */
enum class MaterialShadingModel
{
	// 렌더러 기본 PBR 셰이더다. fur, toon과 furMaskTexture는 쓰지 않는다.
	DefaultLit,
	// 셸 퍼 셰이더다. 털 모양과 색은 fur 값으로 정하고, 털 색에는 baseColor와 baseColorTexture를 곱한다.
	// 노멀, ORM 텍스처와 roughness, metallic은 털 마스크가 비는 맨살 자리에만 쓴다. 발광은 쓰지 않는다.
	Fur,
	// 털과 같은 툰 명암으로 그린다(plainToon). toon 값과 색상, 노멀, ORM, 발광 텍스처, baseColor, roughness, metallic을 쓰고 늘 불투명이다.
	Toon
};

/** 털의 조명 방식이다. 바뀌는 것은 털 픽셀 셰이더뿐이다. */
enum class FurLightingStyle
{
	Lit,
	Toon
};

/** 털 부위가 그림자에 넣는 범위다. 그림자를 드리울지 자체는 이 값이 정하지 않는다. */
enum class FurShadowCast
{
	// 털 겹까지 넣는다. 털 가장자리 모양이 드러나고, 겹 수만큼 그림자 그리기가 늘어난다.
	Full,
	// 피부 겹만 넣는다. 그림자가 일반 메시처럼 피부 윤곽을 따른다.
	Body
};

/** 털 물체가 받는 해 그림자에 자기 털을 어디까지 넣는지다. shadowCast가 Full일 때만 뜻이 있다. */
enum class FurSelfShadow
{
	// 바닥과 같은 그림자를 받는다. 털 위에 셸 깊이의 얼룩이 질 수 있다.
	Full,
	// 자기 털은 몸통만 그림자로 받는다. 다른 물체의 그림자는 그대로 받는다.
	Body
};

/**
 * Fur 셰이딩 모델의 값이다. 이름은 렌더러 DtB_Fur, DtB_FurSim 필드와 같고 범위는 FindInvalidFurMaterialField(FurMaterialFields.h)가 정한다.
 * 길이 단위는 cm이고 시간 단위는 초다. 밀도는 UV 0부터 1 사이의 털 개수다.
 */
struct FurMaterialParameters
{
	// 털 길이(cm)다. 시뮬레이션의 털 길이도 이 값을 쓴다.
	float length = 2.0f;
	// 털 길이를 나눈 겹 수다. 많을수록 부드럽지만 그리는 양이 늘어난다.
	int shellCount = 27;
	float densityU = 82.0f;
	float densityV = 38.0f;
	// 털 한 가닥의 굵기 배율이다.
	float thickness = 1.562f;
	// 가장 짧은 털의 길이 비율(0부터 1)이다.
	float minLength = 0.7f;
	// 뿌리에서 끝으로 갈 때 휘는 정도다. 클수록 끝에서 많이 휜다.
	float bendCurve = 2.0f;
	// 가닥 몸통의 굵기 유지 정도와 끝의 뾰족함이다.
	float body = 6.265f;
	float tipSharp = 4.324f;
	// 가닥 위치를 흩뜨리는 정도(0부터 1)다.
	float scatter = 1.0f;
	// 잔털 밀도 배율과 그 길이 편차(0부터 1)다.
	float fineDensity = 5.0f;
	float fineVariation = 0.245f;

	// 뿌리와 끝의 선형 RGB 색이다.
	Vector3 rootColor = { 0.525f, 0.306f, 0.18f };
	Vector3 tipColor = { 0.949f, 0.78f, 0.549f };
	// 뿌리 쪽을 어둡게 하는 정도와 가닥마다 색을 흔드는 정도(모두 0부터 1)다.
	float rootDarkness = 0.45f;
	float colorJitter = 0.4f;
	// true면 털 색에 baseColorTexture를 곱한다.
	bool multiplyBaseColorTexture = true;

	// Toon이면 MaterialParameters::toon의 명암 값과 아래 털 전용 Toon 값을 함께 쓴다.
	FurLightingStyle lightingStyle = FurLightingStyle::Lit;
	// Lit: 빛이 닿지 않는 쪽까지 밝기를 감싸는 정도다.
	float wrap = 0.5f;
	// Toon(털 전용): 명암 경계를 가닥마다 흔드는 정도(0부터 1)다.
	float shadeJitter = 0.3f;
	// Toon(털 전용): 털끝 역광의 세기와 집중도다.
	float backStrength = 0.6f;
	float backPower = 4.0f;
	// 그림자에 넣는 털 범위다.
	FurShadowCast shadowCast = FurShadowCast::Full;
	// 털 물체가 받는 그림자에 자기 털을 넣는 범위다.
	FurSelfShadow selfShadow = FurSelfShadow::Full;

	// 시뮬레이션: 원래 방향으로 돌아가는 힘(1/s^2)과 흔들림 감쇠(1/s)다.
	float stiffness = 60.0f;
	float damping = 5.0f;
	// 시뮬레이션: 털에 주는 월드 가속도(cm/s^2)다. 실제 중력을 넣으면 털이 눕는다.
	// 기본값은 FurViewer와 처지는 비율(중력 / 강도 / 길이)이 같도록 -3 * (2 / 0.14)로 정했다.
	Vector3 gravity = { 0.0f, -43.0f, 0.0f };
	// 시뮬레이션: 빗질 방향이다. 길이가 클수록 표면 쪽으로 많이 눕는다.
	Vector3 comb = { 0.0f, -0.8f, 0.0f };
};

/**
 * 툰 명암 값이다. Fur 재질의 Toon 조명이 털과 맨살 자리에 쓴다. 이름은 렌더러 DtB_Fur 필드와 같고 범위는 FindInvalidToonShadeField(ToonShadeFields.h)가 정한다.
 */
struct ToonShadeParameters
{
	// 그늘의 선형 RGB 색과 세기(0부터 1)다.
	Vector3 shadeColor = { 0.42f, 0.3f, 0.36f };
	float shadeStrength = 0.85f;
	// 명암 경계 위치(-1부터 1)와 경계 부드러움(0부터 1)이다.
	float shadeThreshold = 0.0f;
	float shadeSoftness = 0.12f;
	// 환경광 양, 가장자리 빛의 세기와 집중도다.
	float envAmount = 0.5f;
	float rimStrength = 0.35f;
	float rimPower = 3.0f;
	// 털이 아닌 면(맨살 자리)의 하이라이트와 금속 반사 세기다. 털에는 쓰지 않는다.
	float specStrength = 0.5f;
	// 조명과 환경광이 없어도 더해지는 바닥 밝기다. 환경광과 가장자리 빛에 같이 더한다.
	float ambient = 0.0f;
};

/** 표면 텍스처와 텍스처 값에 곱할 계수다. 값이라 자유롭게 복사해 다른 재질을 만들 때 쓴다. */
struct MaterialParameters
{
	// 어떤 셰이더 묶음으로 그릴지 정한다. 모델이 쓰지 않는 값은 그리기에 쓰이지 않는다.
	MaterialShadingModel shadingModel = MaterialShadingModel::DefaultLit;

	// 색상 텍스처다. nullptr이면 미설정 상태다.
	std::shared_ptr<const Texture2D> baseColorTexture;

	// 색상 텍스처에 성분별로 곱할 선형 RGB 계수다.
	// 각 성분은 0부터 1까지이며, 흰색이면 텍스처 색상을 유지한다.
	Vector3 baseColor = { 1.0f, 1.0f, 1.0f };

	// 표면을 불투명하게 그릴지, 알파로 배경과 합성할지 지정한다.
	MaterialAlphaMode alphaMode = MaterialAlphaMode::Opaque;

	// Blend에서 색상 텍스처의 알파에 곱하는 선형 계수다. 범위는 0부터 1까지다.
	float baseColorAlpha = 1.0f;

	// 접선 공간 노멀 텍스처다. RGB가 방향 값이라 선형(RGBA8UNorm) 형식이어야 한다.
	// nullptr이면 노멀맵이 없는 정상 상태이며 평평한 기본 노멀을 쓴다.
	std::shared_ptr<const Texture2D> normalTexture;

	// 차폐-거칠기-금속성(ORM) 텍스처다. R은 차폐, G는 거칠기, B는 금속성이며 선형(RGBA8UNorm) 형식이어야 한다.
	// nullptr이면 ORM 텍스처가 없는 정상 상태이며 차폐 없이 거칠기와 금속성 계수만 쓴다.
	std::shared_ptr<const Texture2D> ormTexture;

	// 선형 RGB 발광 계수가 반영된 sRGB 텍스처다. nullptr이면 흰색을 쓰며, 발광 여부와 밝기는 emissiveStrength가 정한다.
	std::shared_ptr<const Texture2D> emissiveTexture;

	// 발광 텍스처에 곱하는 선형 배율이다. 0 이상이며 0이면 발광이 없고, 1보다 크면 블룸에 걸리는 HDR 발광이 된다.
	float emissiveStrength = 0.0f;

	// ORM의 G에 곱할 거칠기 계수다. 범위는 0부터 1까지다.
	// 1이면 텍스처 값을 유지하고, 0이면 최종 거칠기가 0이 된다.
	float roughness = 1.0f;

	// ORM의 B에 곱할 금속성 계수다. 범위는 0부터 1까지다.
	// 1이면 텍스처 값을 유지하고, 0이면 최종 금속성이 0이 된다.
	float metallic = 1.0f;

	// 저장소 루트 기준 픽셀 셰이더(.hlsl) 경로다. 비어 있으면 렌더러의 기본 픽셀 셰이더로 그린다.
	std::string pixelShaderPath;

	// Fur: 털 길이 배율 텍스처(렌더러의 fur map)다. RGB 중 가장 큰 값이 배율이고 0이면 털이 없다.
	// 값이라 선형(RGBA8UNorm) 형식이어야 한다. nullptr이면 전체에 털이 있다.
	std::shared_ptr<const Texture2D> furMaskTexture;

	// Fur: 털 모양, 색, 조명과 시뮬레이션 값이다.
	FurMaterialParameters fur;

	// Fur(Toon 조명), Toon: 툰 명암 값이다.
	ToonShadeParameters toon;

	/** 알파로 배경과 합성하는지다. alphaMode는 DefaultLit만 쓰므로, base에서 Blend를 받아도 다른 모델은 불투명이다. */
	bool UsesAlphaBlend() const { return shadingModel == MaterialShadingModel::DefaultLit && alphaMode == MaterialAlphaMode::Blend; }
};

/**
 * 표면을 그리는 방법이다. 이름과 경로는 정체성이라 복사하지 않고, 값은 parameters에 있다.
 * 다른 재질을 만들 때는 parameters를 복사해 새 이름과 경로로 만든다.
 * 쓰는 쪽은 const로 공유한다. 재질 파일로 만든 재질의 값은 AssetManager::ReloadMaterialFile이 메인 스레드에서 프레임 사이에 같은 객체 안에서 바꿀 수 있으므로,
 * parameters에서 계산한 값을 프레임을 넘겨 들고 있지 않는다.
 */
class Material : public Asset
{
public:
	/** UTF-8 이름, 저장소 루트 기준 경로와 값을 받는다. 파일에서 다시 만들 수 없는 재질은 빈 경로를 쓴다. */
	Material(std::string newName, std::string newPath, MaterialParameters newParameters)
		: Asset(std::move(newName), std::move(newPath)), parameters(std::move(newParameters))
	{
	}

public:
	MaterialParameters parameters;
};
