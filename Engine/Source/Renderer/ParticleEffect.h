#pragma once

#include "Asset.h"
#include "Core/Math/Vector3.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

class Texture2D;

// 렌더러가 버퍼 칸 수를 64의 배수로 올린 값이 16비트를 넘지 않는 최대 수다.
constexpr int MaxParticleCount = 65472;

/** 파티클이 태어나는 자리와 방향이다. 렌더러의 방출 모양과 같은 순서다. */
enum class ParticleEmitShape
{
	// 한 점에서 방출 방향 둘레로 coneAngleDegrees만큼 벌어져 나간다.
	Cone,
	// 반지름 shapeSize.x 안의 무작위 자리에서 바깥쪽으로 나간다.
	Sphere,
	// 반 변 길이 shapeSize인 상자 안의 무작위 자리에서 방출 방향으로 나간다.
	Box
};

/** 파티클 색을 화면에 섞는 방식이다. */
enum class ParticleBlendMode
{
	// 색을 더해 빛나 보인다. 검정에 가까울수록 보이지 않는다.
	Additive,
	// 받은 조명에 파티클 색을 곱한다. 먼지나 연기처럼 보인다.
	Lit
};

/** 새 파티클을 내보내는 방식이다. */
enum class ParticleEmitMode
{
	// 죽은 칸이 계속 다시 태어난다.
	Continuous,
	// burstInterval 간격마다 burstCount 범위의 개수를 한 번에 내보낸다.
	Burst
};

/**
 * 방출기 하나의 동작 값이다. 길이 단위는 cm, 시간 단위는 초다.
 * 범위 검사는 FindInvalidParticleField가 한다.
 */
struct ParticleSettings
{
	// 동시에 살아 있을 수 있는 최대 수다. 렌더러가 64의 배수로 올려 버퍼를 만든다.
	int maxParticles = 256;
	ParticleEmitShape shape = ParticleEmitShape::Cone;
	// Cone에서 방출 방향으로부터 벌어지는 최대 각도다.
	float coneAngleDegrees = 20.0f;
	// Sphere는 x만 반지름으로 쓰고, Box는 세 축의 반 변 길이로 쓴다.
	Vector3 shapeSize = { 0.0f, 0.0f, 0.0f };
	// 태어날 때의 속력 범위이며 단위는 cm/s다.
	float speedMin = 180.0f;
	float speedMax = 300.0f;
	float lifeMin = 1.0f;
	float lifeMax = 2.0f;
	// 태어날 때의 크기 범위이며 사각형의 반 변 길이(cm)다.
	float sizeMin = 2.0f;
	float sizeMax = 4.0f;
	// 수명이 끝날 때의 크기 배율이다. 1이면 크기가 그대로다.
	float sizeEnd = 1.0f;
	// 중력을 포함한 가속도이며 단위는 cm/s^2다.
	Vector3 acceleration = { 0.0f, -300.0f, 0.0f };
	// 초당 속도가 줄어드는 비율이다.
	float drag = 0.0f;
	// 태어날 때와 수명이 끝날 때의 선형 RGB 색이다. 실제 색은 brightness를 곱한 값이다.
	Vector3 startColor = { 1.0f, 0.4f, 0.1f };
	Vector3 endColor = { 0.0f, 0.0f, 0.0f };
	// 두 색에 곱하는 HDR 배율이다.
	float brightness = 4.0f;
	ParticleBlendMode blendMode = ParticleBlendMode::Additive;
	ParticleEmitMode emitMode = ParticleEmitMode::Continuous;
	// Burst 한 번에 내보낼 수의 범위다. 매번 두 값 사이에서 고르며, 실제 수는 그 순간의 빈 칸 수를 넘지 않는다.
	int burstCountMin = 32;
	int burstCountMax = 32;
	// Burst 사이 간격(초)이다. 두 값 사이에서 고르므로 크기 순서는 요구하지 않는다.
	float burstIntervalMin = 0.5f;
	float burstIntervalMax = 2.0f;
	// 이 개수 이상 내보낸 Burst를 강한 Burst로 기록한다. 0이면 강한 Burst를 쓰지 않는다.
	int strongBurstCount = 0;
	// burstSource가 터진 프레임에 함께 내보낼 수다. 0이면 연결하지 않고, 평소에는 자체 Burst 간격도 쓴다.
	int linkedBurstCount = 0;
	// burstSource의 Burst가 강한 Burst일 때 linkedBurstCount 대신 쓰는 수다. 0이면 linkedBurstCount를 쓴다.
	int linkedStrongBurstCount = 0;
	// Burst 순간 방출 위치에 켜는 점광원의 선형 RGB 색이다.
	Vector3 flashColor = { 1.0f, 0.8f, 0.5f };
	// 섬광 세기다. 0이면 섬광을 켜지 않는다.
	float flashIntensity = 0.0f;
	// 섬광이 닿는 거리(cm)다.
	float flashRange = 300.0f;
	// 섬광이 꺼질 때까지의 시간(초)이다.
	float flashDuration = 0.08f;
	// 강한 Burst의 섬광 세기에 곱하는 배율이다.
	float strongFlashMultiplier = 1.0f;
	// 저장소 루트 기준 .png 경로다. 없으면 둥근 점으로 그린다. 파일이 있는지는 AssetManager가 불러올 때 본다.
	std::optional<std::string> texturePath;
};

/**
 * 범위를 벗어난 첫 필드의 이름(파티클 파일의 항목 이름)을 반환하고, 모두 맞으면 nullopt를 반환한다.
 * maxParticles는 1 이상 MaxParticleCount 이하, coneAngle은 0 이상 180 이하, 수명은 유한한 양수,
 * burstCountMin은 1 이상, burstCountMax는 burstCountMin 이상이며 둘 다 MaxParticleCount 이하, burstInterval은 유한한 양수,
 * strongBurstCount와 두 연결 개수는 0 이상 MaxParticleCount 이하이고 연결 개수는 Burst에서만 쓴다,
 * acceleration은 유한한 값, 세 색은 0 이상 1 이하, 나머지 실수는 유한한 0 이상이다. 열거형 값은 검사하지 않는다.
 */
std::optional<std::string_view> FindInvalidParticleField(const ParticleSettings& settings);

/**
 * 파티클 효과 하나의 값이다. 이름과 경로는 정체성이라 복사하지 않고, 값은 settings에 있다.
 * 쓰는 쪽은 const로 공유한다. 파일로 만든 효과의 값은 AssetManager::ReloadParticleEffectFile이 메인 스레드에서 프레임 사이에 같은 객체 안에서 바꿀 수 있으므로,
 * settings에서 계산한 값을 프레임을 넘겨 들고 있지 않는다.
 */
class ParticleEffect : public Asset
{
public:
	/** UTF-8 이름, 저장소 루트 기준 경로, 값과 settings.texturePath로 불러온 텍스처를 받는다. 파일에서 다시 만들 수 없는 효과는 빈 경로를 쓴다. */
	ParticleEffect(std::string newName, std::string newPath, ParticleSettings newSettings, std::shared_ptr<const Texture2D> newTexture)
		: Asset(std::move(newName), std::move(newPath)), settings(std::move(newSettings)), texture(std::move(newTexture))
	{
	}

public:
	ParticleSettings settings;
	// settings.texturePath로 불러온 텍스처다. 경로가 없으면 nullptr이다.
	std::shared_ptr<const Texture2D> texture;
};
