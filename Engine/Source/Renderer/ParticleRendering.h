#pragma once

#include "DataHub_Types.h"

#include <DirectXMath.h>

#include <cstdint>
#include <span>
#include <string>

struct ParticleSettings;
struct Transform;
struct Vector3;
enum class ParticleBlendMode;

// 파티클 계산 셰이더(Engine/Content/Shaders/Particle/particleSim.hlsli)의 ParticleSimCB와 같은 배치다. 필드 이름과 순서를 셰이더와 맞춘다.
// float3가 16바이트 경계를 넘지 않게 4바이트 값과 짝지어 한 줄 안에 둔다. 방출기 하나에 하나이며, 계산 액션의 확장 칸 0으로 넘긴다.
struct alignas(256) DtB_ParticleSim : Hakko::DataHub::DataBox_Custom
{
	// 이번에 진행할 시간(초)이다.
	float dt;
	// 셰이더 난수 씨앗이다. 프레임마다 달라지기만 하면 된다.
	float time;
	// Continuous만 읽는다. 버퍼 칸 중 다시 태어나는 비율이며 0이면 새로 내보내지 않는다.
	float emitRatio;
	// ParticleEmitShape 값이다(0 = Cone, 1 = Sphere, 2 = Box).
	std::uint32_t shape;
	// 방출기의 현재 월드 위치다. Continuous와 지연 출생 위치를 따라가는 Burst가 읽는다.
	DirectX::XMFLOAT3 emitPosition;
	// 라디안이다. Cone만 읽는다.
	float coneAngle;
	DirectX::XMFLOAT3 emitDirection;
	float drag;
	DirectX::XMFLOAT3 shapeSize;
	// Burst만 읽는다. 이번 프레임에 태어날 개수이며 0이면 살아 있는 입자만 움직인다.
	std::uint32_t spawnCount;
	DirectX::XMFLOAT3 acceleration;
	float sizeEnd;
	float speedMin;
	float speedMax;
	float lifeMin;
	float lifeMax;
	float sizeMin;
	float sizeMax;
	// 입자마다 태어날 때 고르는 밝기 배율 범위(0~1)다.
	float brightnessScaleMin;
	float brightnessScaleMax;
	// brightness를 곱한 HDR 색이다.
	DirectX::XMFLOAT3 colorStart;
	// 이번에 태어나는 입자의 밝기에 곱하는 Burst 배율이다. 연결 방출로 터진 Burst만 1이 아니며 Continuous는 1이다.
	float burstBrightness;
	DirectX::XMFLOAT3 colorEnd;
	// 꼬리를 줄이기 시작하는 나이 비율(0~1)이다. 1이면 줄이지 않는다.
	float streakTaperStart;
	// 입자마다 태어날 때 고르는 꼬리 배율(초) 범위다. Billboard면 0이라 모두 둥근 점이다.
	float streakScaleMin;
	float streakScaleMax;
	// 텍스처를 나눈 아틀라스 열과 행 수(1 이상)다. 1 x 1이면 텍스처 전체다.
	std::uint32_t atlasColumns;
	std::uint32_t atlasRows;
	// 꼬리가 펼쳐지고 색이 감쇠하기 시작할 때까지 걸리는 시간(초)이다.
	float streakRevealDuration;
	// 방출기 스케일 행렬의 X, Y, Z 행이다(행 벡터 규칙). 스케일 1 기준의 오프셋, 속도, 가속도를 방출기 축 방향으로 늘인다.
	DirectX::XMFLOAT3 scaleAxisX;
	DirectX::XMFLOAT3 scaleAxisY;
	// 입자 크기 배율이다. 월드 스케일 세 축 절댓값의 최댓값이다.
	float sizeScale;
	DirectX::XMFLOAT3 scaleAxisZ;
	// 지연 중에는 입자 위치를 방출기 기준 오프셋으로 저장한다. Burst만 쓴다.
	std::uint32_t burstFollowEmitterUntilBirth;
	float horizontalTurbulenceAcceleration;
	float sizeGrowDuration;
	// 충돌 평면의 월드 Y 높이(cm)다.
	float floorBounceHeight;
	// 접촉마다 되돌리는 수직 속도 비율(0~1)이다. 0이면 닿자마자 바닥에 눕는다.
	float floorBounceRestitution;
	// 1이면 평면 충돌을 쓴다.
	std::uint32_t floorBounceEnabled;
	// 바닥에 누운 입자의 수평 속도가 초당 줄어드는 비율이다.
	float floorBounceFriction;
	float floorBouncePad[2];
};

/** 엔진 파티클 셰이더의 렌더러 자원 등록과 계산, 그리기 요청이다. 등록 결과는 렌더러에 이름으로 다시 묻는다(GetDrawPropId, GetShaderId). */
namespace ParticleRendering
{
	// 셰이더의 PARTICLE_GROUP(numthreads)과 같다. 버퍼 칸 수는 이 배수로 올린다.
	inline constexpr std::uint32_t ThreadGroupSize = 64;
	// 셰이더 particle.hlsli의 Particle 크기(바이트)다.
	inline constexpr std::uint32_t ParticleStride = 84;

	// Burst 입자 하나의 출생 값이다. 셰이더 particle.hlsli의 ParticleBirth와 같은 48바이트 배치이며, Burst 계산이 번호표 번호로 한 줄씩 읽는다.
	struct ParticleBirth
	{
		// 출발 위치(월드, cm)다. 방출 모양의 오프셋은 이 위치에서 더한다.
		DirectX::XMFLOAT3 position;
		// 출생 지연(초)이다. 0이면 바로 태어나고, 양수면 그동안 크기 0으로 칸을 차지한 채 기다린다.
		float delay = 0.0f;
		// 방출 축(월드)이다. 길이 0이면 셰이더가 위쪽(+Y)을 쓴다.
		DirectX::XMFLOAT3 direction;
		// 속력과 수명을 고르는 위치(0~1)다. 음수면 셰이더가 둘을 따로 무작위로 고른다.
		float speedLifeT = -1.0f;
		// 이 줄의 아틀라스 칸 번호다. -1이면 셰이더가 무작위로 고른다. 0 이상이면 방출기의 칸 수보다 작다.
		std::int32_t atlasCell = -1;
		// 월드 XZ 평면에 더하는 무작위 초기 속도의 최댓값(cm/s)이다.
		float horizontalSpeedMax = 0.0f;
		float pad1 = 0.0f;
		float pad2 = 0.0f;
	};
	static_assert(sizeof(ParticleBirth) == 48, "ParticleBirth must match the shader layout.");

	// 셰이더 particle.hlsli의 Particle과 같은 84바이트 배치다. CPU가 직접 쓰는 Pulse 입자에만 쓴다.
	struct Particle
	{
		// 월드 위치(cm)와 남은 수명(초)이다. 그리기는 수명을 보지 않는다.
		DirectX::XMFLOAT3 position;
		float life = 0.0f;
		DirectX::XMFLOAT3 velocity;
		float lifeMax = 0.0f;
		// HDR 색이다. a는 1이다.
		DirectX::XMFLOAT4 color;
		// 사각형의 반 변 길이(cm)다. 0이면 보이지 않는다.
		float size = 0.0f;
		float sizeBirth = 0.0f;
		float brightness = 1.0f;
		// 꼬리 배율(초)이다. 0이면 둥근 점 사각형이다.
		float streak = 0.0f;
		float streakBirth = 0.0f;
		// 아틀라스 칸 번호와 열 | (행 << 16)이다. 1 x 1이면 텍스처 전체다.
		std::uint32_t atlasCell = 0;
		std::uint32_t atlasGrid = 1u | (1u << 16);
		float streakRevealDuration = 0.0f;
		// 1이면 충돌 평면에 누워 수평으로만 움직인다. Pulse는 쓰지 않는다.
		std::uint32_t floorResting = 0;
	};
	static_assert(sizeof(Particle) == ParticleStride, "Particle must match the shader layout.");

	// 방출기 하나의 GPU 버퍼다. 소유는 이 값을 든 쪽이며 ReleaseBuffers로 해제한다.
	struct ParticleBuffers
	{
		// DataHub에 등록한 입자 버퍼 이름이다. 해제한 이름은 같은 프레임에 다시 쓸 수 없어 부르는 쪽이 매번 새 이름을 준다.
		std::wstring name;
		// ThreadGroupSize의 배수로 올린 칸 수다. 0이면 생성에 실패한 것이다.
		std::uint32_t bufferCount = 0;
		// Burst만 있는 번호표 버퍼 이름이다. 셰이더가 이번 Burst에 태어난 수를 세는 정수 하나다.
		std::wstring counterName;
		// 번호표 버퍼의 칸 수(1)다. 0이면 없거나 생성에 실패한 것이다.
		std::uint32_t counterCount = 0;
		// Burst만 있는 출생 표 버퍼 이름이다.
		std::wstring birthName;
		// 출생 표의 줄 수이며 bufferCount와 같다. 0이면 없거나 생성에 실패한 것이다.
		std::uint32_t birthCount = 0;
	};

	/** Burst 계산에 필요한 번호표와 출생 표가 모두 있으면 true다. 하나라도 없으면 그 Burst 방출기는 계산하지도 그리지도 않는다. */
	inline bool HasBurstBuffers(const ParticleBuffers& buffers)
	{
		return buffers.counterCount != 0 && buffers.birthCount != 0;
	}

	/** 파티클 DataBox 타입을 등록한다. 렌더러 Init 전에 한 번 부른다. Init 뒤에 등록한 타입의 칸은 렌더러가 무시한다. */
	void RegisterDataBoxTypes();

	/**
	 * 파티클 셰이더 다섯 개(계산 2, VS 1, PS 2)와 DrawProp 두 개(가산, Lit)를 등록한다. DataHub 초기화 뒤 메인 스레드에서 부른다.
	 * 하나라도 실패하면 false다. 이때 계산과 그리기 함수가 false를 반환하므로 파티클은 그려지지 않는다.
	 */
	bool RegisterShaders();

	/**
	 * requestedCount(1 이상 MaxParticleCount 이하)칸의 입자 버퍼를 name으로 만든다.
	 * counterName과 birthName은 Burst일 때만 주며 둘 다 비어 있지 않으면 번호표 버퍼와 출생 표 버퍼(입자 버퍼와 같은 줄 수)도 만든다.
	 * 만든 프레임에 업로드 명령을 보낸다. 실패한 버퍼는 칸 수가 0이며 경고를 남긴다.
	 */
	ParticleBuffers CreateBuffers(const std::wstring& name, const std::wstring& counterName, const std::wstring& birthName, int requestedCount);

	/** Pulse용 1칸짜리 동적 입자 버퍼를 name으로 만든다. 번호표와 출생 표는 없다. 만든 프레임에 업로드 명령을 보내고, 실패하면 칸 수 0과 경고다. */
	ParticleBuffers CreatePulseBuffer(const std::wstring& name);

	/**
	 * Pulse 입자 하나를 만든다. elapsedSeconds는 소스의 마지막 Burst 뒤 흐른 시간(초)이며 pulseDuration 이상이면 평소 모습이다.
	 * peakSize(cm)는 스케일 1 기준의 이번 Pulse 최대 크기다. visible이 false면 크기 0이다.
	 * emitter는 방출기의 월드 변환이며, 위치에 입자를 두고 크기에 월드 스케일 배율을 곱한다.
	 */
	Particle MakePulse(const ParticleSettings& settings, const Transform& emitter, float elapsedSeconds, double playbackSeconds, float peakSize, bool visible);

	/** buffers(CreatePulseBuffer)의 칸을 particle로 덮어쓰고 이번 프레임에 반영되게 한다. 버퍼가 없거나 덮어쓰지 못하면 false다. */
	bool WritePulse(const ParticleBuffers& buffers, const Particle& particle);

	/** buffers가 만든 버퍼를 해제한다. 생성에 실패한 버퍼는 건너뛴다. */
	void ReleaseBuffers(const ParticleBuffers& buffers);

	/**
	 * Burst를 쏘는 프레임에 번호표를 0으로 되돌리고 출생 표를 births로 덮어쓴다. births의 i번째 줄은 i번째로 태어나는 입자가 읽는다.
	 * births는 이번 Burst 개수 이상, birthCount 이하여야 하며 남는 줄은 0으로 채운다. 버퍼가 없거나 births가 길면 false다.
	 */
	bool BeginBurst(const ParticleBuffers& buffers, std::span<const ParticleBirth> births);

	/**
	 * settings와 방출기의 월드 변환, 방출 방향(월드)으로 계산 값을 만든다. 방출 위치는 emitter의 위치이며, 방출 모양과 입자 크기, 속도, 가속도는 emitter의 스케일로 늘인다.
	 * emitRatio와 burstBrightness는 1, spawnCount는 0이며 부르는 쪽이 방출 방식에 맞게 바꾼다.
	 */
	DtB_ParticleSim MakeSimulation(const ParticleSettings& settings, const Transform& emitter, const Vector3& emitDirection, float deltaSeconds, float randomTime);

	/**
	 * layer의 계산 칸 slot에 buffers의 계산을 넣는다. 번호표 버퍼가 있으면 Burst, 없으면 Continuous 셰이더를 쓴다. simId는 DtB_ParticleSim이다.
	 * Burst는 출생 표도 있어야 한다(HasBurstBuffers).
	 * 버퍼나 셰이더가 없으면 칸을 끄고 false를 반환한다.
	 */
	bool SetCompute(const ParticleBuffers& buffers, std::uint8_t layer, std::uint8_t slot, Hakko::DataHub::DataBoxID simId);

	/**
	 * buffers의 입자를 사각형 인스턴스로 layer의 반투명 액션에 그린다. texturePropID 0은 둥근 점이다.
	 * depth는 다른 반투명 요청과의 앞뒤 순서 값이다. 버퍼나 DrawProp이 없으면 false다.
	 */
	bool SendDraw(const ParticleBuffers& buffers, ParticleBlendMode blendMode, Hakko::DataHub::TexPropID texturePropID, std::uint16_t depth, std::uint8_t layer);
}
