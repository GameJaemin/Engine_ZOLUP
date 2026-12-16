#include "Renderer/ParticleRendering.h"

#include "Core/Log.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "Renderer/HakkoResources.h"
#include "Renderer/ParticleEffect.h"

#include "DataHub.h"
#include "DataHub_DataBoxCustomizer.h"
#include "DataHub_Interface.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

namespace
{
	// 파티클 셰이더 폴더다. 렌더러가 셰이더 파일의 폴더도 include 경로로 넘겨 옆의 particle.hlsli를 찾는다.
	constexpr const char* ParticleShaderDirectory = "Engine/Content/Shaders/Particle/";

	// 계산 셰이더 파일 이름이다. 등록과 매 프레임 조회가 같은 이름을 쓴다.
	constexpr const char* ContinuousShaderFileName = "particleContinuous_CS.hlsl";
	constexpr const char* BurstShaderFileName = "particleBurst_CS.hlsl";

	constexpr const char* AdditiveDrawPropName = "Particle_Additive";
	constexpr const char* LitDrawPropName = "Particle_Lit";

	// 계산 액션의 확장 칸이다. 셰이더의 ACTION_EXT_CB(0)과 맞춘다.
	constexpr std::uint8_t ComputeSimSlot = 0;

	std::string MakeShaderPath(const char* fileName)
	{
		return std::string(ParticleShaderDirectory) + fileName;
	}

	/** name의 DrawProp을 만든다. 이미 있으면 그대로 쓴다. 실패하면 로그를 남기고 false를 반환한다. */
	bool CreateParticleDrawProp(const char* name, const Hakko::DataHub::DrawProp& prop)
	{
		if (Hakko::DataHub::GetDrawPropId(name) != 0) { return true; }
		if (Hakko::DataHub::CreateDrawProp(name, prop) != 0) { return true; }
		Log::Write(LogLevel::Error, "Particle", std::string("Failed to create particle draw setting: ") + name);
		return false;
	}

	/** name의 컴퓨트 버퍼 해제를 요청한다. 실제 해제는 같은 프레임의 렌더러 처리에서 일어난다. */
	void ReleaseComputeBuffer(const std::wstring& name)
	{
		if (!Hakko::DataHub::ReleaseComputeBuffer(name))
		{
			Log::Write(LogLevel::Warning, "Particle", "Failed to release particle buffer");
			return;
		}

		Hakko::DataHub::RTB_UpdateResources release{};
		release.command = Hakko::DataHub::RTBCMD_Release_Resource;
		Hakko::DataHub::SendRTB(release);
	}

	DirectX::XMFLOAT3 ToFloat3(const Vector3& value)
	{
		return { value.x, value.y, value.z };
	}

	/** 입자 크기에 곱할 배율이다. 빌보드 크기는 값이 하나라 월드 스케일 세 축 절댓값의 최댓값을 쓴다. */
	float GetSizeScale(const Transform& emitter)
	{
		return (std::max)({ std::abs(emitter.scale.x), std::abs(emitter.scale.y), std::abs(emitter.scale.z) });
	}

	/**
	 * 월드 방향의 값을 방출기 축 기준으로 늘이는 행렬 R^T * S * R의 세 행을 simulation에 채운다(행 벡터 규칙).
	 * R의 행은 회전된 로컬 X, Y, Z 축이므로 (i, j) 칸은 축 k마다 R[k][i] * scale[k] * R[k][j]를 더한 값이다.
	 */
	void SetScaleAxes(DtB_ParticleSim& simulation, const Transform& emitter)
	{
		const Matrix4x4 rotation = Matrix4x4::CreateFromQuaternion(emitter.rotation);
		const float scale[3] = { emitter.scale.x, emitter.scale.y, emitter.scale.z };
		float rows[3][3] = {};
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 3; ++column)
			{
				for (int axis = 0; axis < 3; ++axis) { rows[row][column] += rotation.m[axis][row] * scale[axis] * rotation.m[axis][column]; }
			}
		}
		simulation.scaleAxisX = { rows[0][0], rows[0][1], rows[0][2] };
		simulation.scaleAxisY = { rows[1][0], rows[1][1], rows[1][2] };
		simulation.scaleAxisZ = { rows[2][0], rows[2][1], rows[2][2] };
	}
}

namespace ParticleRendering
{
	void RegisterDataBoxTypes()
	{
		Hakko::DataHub::DataBoxCustomizer::RegisterCustomDataBox<DtB_ParticleSim>();
	}

	bool RegisterShaders()
	{
		// 하나가 실패해도 나머지 오류도 한 번에 보이도록 모두 등록해 본다.
		const Hakko::DataHub::ShaderID continuousCS = HakkoResources::FindOrRegisterShader(MakeShaderPath(ContinuousShaderFileName), Hakko::DataHub::ShaderType_CS);
		const Hakko::DataHub::ShaderID burstCS = HakkoResources::FindOrRegisterShader(MakeShaderPath(BurstShaderFileName), Hakko::DataHub::ShaderType_CS);
		const Hakko::DataHub::ShaderID vertexShader = HakkoResources::FindOrRegisterShader(MakeShaderPath("particle_VS.hlsl"), Hakko::DataHub::ShaderType_VS);
		const Hakko::DataHub::ShaderID additivePS = HakkoResources::FindOrRegisterShader(MakeShaderPath("particle_PS.hlsl"), Hakko::DataHub::ShaderType_PS);
		const Hakko::DataHub::ShaderID litPS = HakkoResources::FindOrRegisterShader(MakeShaderPath("particleLit_PS.hlsl"), Hakko::DataHub::ShaderType_PS);
		if (continuousCS == 0 || burstCS == 0 || vertexShader == 0 || additivePS == 0 || litPS == 0) { return false; }

		// 렌더러 기본 파티클과 같은 설정이다. 깊이는 읽기만 하고, 양면을 그리고, 색을 더한다. 정점은 사각형 메쉬의 위치만 쓴다.
		Hakko::DataHub::DrawProp additive{};
		additive.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Translucent;
		additive.cullType = Hakko::DataHub::DrawProp_CullType_None;
		additive.blendType = Hakko::DataHub::DrawProp_BlendType_Addtive;
		additive.vertexType = Hakko::DataHub::VertexType_Simple;
		additive.VSId = vertexShader;
		additive.PSId = additivePS;

		Hakko::DataHub::DrawProp lit = additive;
		lit.PSId = litPS;

		const bool additiveCreated = CreateParticleDrawProp(AdditiveDrawPropName, additive);
		const bool litCreated = CreateParticleDrawProp(LitDrawPropName, lit);
		return additiveCreated && litCreated;
	}

	ParticleBuffers CreateBuffers(const std::wstring& name, const std::wstring& counterName, const std::wstring& birthName, int requestedCount)
	{
		ParticleBuffers result;
		result.name = name;
		result.counterName = counterName;
		result.birthName = birthName;

		// 계산은 스레드 그룹 단위로 돌므로 칸 수를 그룹 배수로 올린다. 그리기 인스턴스 수가 16비트라 그 안에 들어야 한다.
		const std::uint32_t requested = requestedCount > 0 ? static_cast<std::uint32_t>(requestedCount) : 0;
		const std::uint32_t rounded = (requested + ThreadGroupSize - 1) / ThreadGroupSize * ThreadGroupSize;
		if (requested == 0 || rounded > 0xFFFF)
		{
			Log::Write(LogLevel::Warning, "Particle", "Particle count is out of range");
			return result;
		}

		Hakko::DataHub::ComputeBuffer particles;
		particles.stride = ParticleStride;
		particles.count = rounded;
		// 0으로 채운 칸은 수명 0, 크기 0이라 태어나기 전까지 보이지 않는다.
		particles.data.resize(static_cast<std::size_t>(particles.stride) * particles.count);
		if (Hakko::DataHub::CreateComputeBuffer(name.c_str(), particles) != 0) { result.bufferCount = rounded; }
		else { Log::Write(LogLevel::Warning, "Particle", "Failed to create particle buffer"); }

		if (!counterName.empty() && !birthName.empty())
		{
			// 방출기마다 따로 두므로 칸은 하나다. 쏘는 프레임마다 0으로 덮어써서 동적 버퍼로 만든다.
			Hakko::DataHub::ComputeBuffer counter;
			counter.stride = sizeof(std::uint32_t);
			counter.count = 1;
			counter.data.resize(sizeof(std::uint32_t));
			counter.isDynamic = true;
			if (Hakko::DataHub::CreateComputeBuffer(counterName.c_str(), counter) != 0) { result.counterCount = 1; }
			else { Log::Write(LogLevel::Warning, "Particle", "Failed to create particle counter"); }

			// 번호표 번호는 입자 버퍼 칸 수를 넘지 않으므로 같은 줄 수면 늘 맞다. 동적 버퍼는 크기를 바꿀 수 없어 Burst 개수와 관계없이 이 크기로 둔다.
			Hakko::DataHub::ComputeBuffer births;
			births.stride = sizeof(ParticleBirth);
			births.count = rounded;
			births.data.resize(static_cast<std::size_t>(births.stride) * births.count);
			births.isDynamic = true;
			if (Hakko::DataHub::CreateComputeBuffer(birthName.c_str(), births) != 0) { result.birthCount = rounded; }
			else { Log::Write(LogLevel::Warning, "Particle", "Failed to create particle birth table"); }
		}

		// 만든 프레임에 업로드 명령을 보내야 이후 해제로 ID가 어긋나지 않는다.
		if (result.bufferCount != 0 || result.counterCount != 0 || result.birthCount != 0)
		{
			Hakko::DataHub::RTB_UpdateResources upload{};
			upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
			Hakko::DataHub::SendRTB(upload);
		}
		return result;
	}

	ParticleBuffers CreatePulseBuffer(const std::wstring& name)
	{
		ParticleBuffers result;
		result.name = name;

		// 계산 액션이 없어 스레드 그룹 배수로 올리지 않는다. CPU가 매 프레임 통째로 덮어써서 동적 버퍼로 만든다.
		Hakko::DataHub::ComputeBuffer particle;
		particle.stride = ParticleStride;
		particle.count = 1;
		particle.data.resize(ParticleStride);
		particle.isDynamic = true;
		if (Hakko::DataHub::CreateComputeBuffer(name.c_str(), particle) == 0)
		{
			Log::Write(LogLevel::Warning, "Particle", "Failed to create particle pulse buffer");
			return result;
		}
		result.bufferCount = 1;

		// 만든 프레임에 업로드 명령을 보내야 이후 해제로 ID가 어긋나지 않는다.
		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);
		return result;
	}

	Particle MakePulse(const ParticleSettings& settings, const Transform& emitter, float elapsedSeconds, double playbackSeconds, float peakSize, bool visible)
	{
		// 소스가 터진 순간 1, pulseDuration이 지나면 0이다. smoothstep으로 처음과 끝을 부드럽게 한다.
		const float t = std::clamp(elapsedSeconds / settings.pulseDuration, 0.0f, 1.0f);
		const float amount = 1.0f - t * t * (3.0f - 2.0f * t);
		const float size = visible ? std::lerp(settings.pulseIdleSize, peakSize, amount) * GetSizeScale(emitter) : 0.0f;
		const Vector3 color = settings.startColor * std::lerp(settings.pulseIdleBrightness, settings.brightness, amount);

		Particle particle;
		particle.position = ToFloat3(emitter.position);
		particle.life = 1.0f;
		particle.velocity = { 0.0f, 0.0f, 0.0f };
		particle.lifeMax = 1.0f;
		particle.color = { color.x, color.y, color.z, 1.0f };
		particle.size = size;
		particle.sizeBirth = size;

		const auto frameCount = static_cast<std::uint32_t>(settings.atlasColumns * settings.atlasRows);
		if (settings.pulseAtlasFramesPerSecond > 0.0f && frameCount > 1)
		{
			const double framesPerSecond = settings.pulseAtlasFramesPerSecond;
			const double cycleSeconds = frameCount / framesPerSecond;
			const double frame = std::fmod(playbackSeconds, cycleSeconds) * framesPerSecond;
			particle.atlasCell = (std::min)(static_cast<std::uint32_t>(frame), frameCount - 1);
			particle.atlasGrid = static_cast<std::uint32_t>(settings.atlasColumns) | (static_cast<std::uint32_t>(settings.atlasRows) << 16);
		}
		return particle;
	}

	bool WritePulse(const ParticleBuffers& buffers, const Particle& particle)
	{
		if (buffers.bufferCount != 1) { return false; }

		Hakko::DataHub::ComputeBuffer data;
		data.stride = ParticleStride;
		data.count = 1;
		data.data.resize(ParticleStride);
		std::memcpy(data.data.data(), &particle, sizeof(Particle));
		if (!Hakko::DataHub::UpdateDynamicComputeBuffer(buffers.name, std::move(data))) { return false; }

		// 같은 프레임의 그리기가 새 값을 읽게 한다. 명령 하나가 이 프레임에 덮어쓴 버퍼를 모두 올린다.
		Hakko::DataHub::RTB_UpdateResources update{};
		update.command = Hakko::DataHub::RTBCMD_Update_Dynamic;
		Hakko::DataHub::SendRTB(update);
		return true;
	}

	void ReleaseBuffers(const ParticleBuffers& buffers)
	{
		// 생성에 실패한 버퍼는 DataHub에 없으므로 해제하지 않는다.
		if (buffers.bufferCount != 0) { ReleaseComputeBuffer(buffers.name); }
		if (buffers.counterCount != 0) { ReleaseComputeBuffer(buffers.counterName); }
		if (buffers.birthCount != 0) { ReleaseComputeBuffer(buffers.birthName); }
	}

	bool BeginBurst(const ParticleBuffers& buffers, std::span<const ParticleBirth> births)
	{
		if (!HasBurstBuffers(buffers) || births.size() > buffers.birthCount) { return false; }

		// 되돌리지 않으면 지난 Burst 번호부터 이어 세어 새로 태어나지 않는다.
		Hakko::DataHub::ComputeBuffer zero;
		zero.stride = sizeof(std::uint32_t);
		zero.count = buffers.counterCount;
		zero.data.resize(static_cast<std::size_t>(zero.stride) * zero.count);
		if (!Hakko::DataHub::UpdateDynamicComputeBuffer(buffers.counterName, std::move(zero))) { return false; }

		// 동적 버퍼는 통째로만 덮어쓸 수 있어 줄 수 전체를 보낸다. 이번 Burst 개수 뒤의 줄은 읽히지 않는다.
		Hakko::DataHub::ComputeBuffer table;
		table.stride = sizeof(ParticleBirth);
		table.count = buffers.birthCount;
		table.data.resize(static_cast<std::size_t>(table.stride) * table.count);
		if (!births.empty()) { std::memcpy(table.data.data(), births.data(), births.size_bytes()); }
		if (!Hakko::DataHub::UpdateDynamicComputeBuffer(buffers.birthName, std::move(table))) { return false; }

		// 같은 프레임에 보내야 그 프레임의 계산이 새 번호표와 출생 표를 읽는다. 명령 하나가 이 프레임에 덮어쓴 버퍼를 모두 올린다.
		Hakko::DataHub::RTB_UpdateResources update{};
		update.command = Hakko::DataHub::RTBCMD_Update_Dynamic;
		Hakko::DataHub::SendRTB(update);
		return true;
	}

	DtB_ParticleSim MakeSimulation(const ParticleSettings& settings, const Transform& emitter, const Vector3& emitDirection, float deltaSeconds, float randomTime)
	{
		DtB_ParticleSim simulation{};
		simulation.dt = deltaSeconds;
		simulation.time = randomTime;
		simulation.emitRatio = 1.0f;
		simulation.shape = static_cast<std::uint32_t>(settings.shape);
		simulation.emitPosition = ToFloat3(emitter.position);
		simulation.coneAngle = Math::DegreesToRadians(settings.coneAngleDegrees);
		simulation.emitDirection = ToFloat3(emitDirection);
		simulation.drag = settings.drag;
		simulation.horizontalTurbulenceAcceleration = settings.horizontalTurbulenceAcceleration;
		simulation.shapeSize = ToFloat3(settings.shapeSize);
		simulation.spawnCount = 0;
		simulation.acceleration = ToFloat3(settings.acceleration);
		simulation.sizeEnd = settings.sizeEnd;
		simulation.sizeGrowDuration = settings.sizeGrowDuration;
		simulation.speedMin = settings.speedMin;
		simulation.speedMax = settings.speedMax;
		simulation.lifeMin = settings.lifeMin;
		simulation.lifeMax = settings.lifeMax;
		simulation.sizeMin = settings.sizeMin;
		simulation.sizeMax = settings.sizeMax;
		simulation.brightnessScaleMin = settings.brightnessScaleMin;
		simulation.brightnessScaleMax = settings.brightnessScaleMax;
		simulation.colorStart = ToFloat3(settings.startColor * settings.brightness);
		simulation.burstBrightness = 1.0f;
		simulation.colorEnd = ToFloat3(settings.endColor * settings.brightness);
		// 그리기 모드는 여기서만 판단한다. Billboard면 꼬리 배율 0으로 보내 셰이더가 둥근 점으로 그린다.
		const bool stretched = settings.renderMode == ParticleRenderMode::StretchedBillboard;
		simulation.streakTaperStart = settings.streakTaperStart;
		simulation.streakScaleMin = stretched ? settings.streakSpeedScaleMin : 0.0f;
		simulation.streakScaleMax = stretched ? settings.streakSpeedScaleMax : 0.0f;
		simulation.atlasColumns = static_cast<std::uint32_t>(settings.atlasColumns);
		simulation.atlasRows = static_cast<std::uint32_t>(settings.atlasRows);
		simulation.streakRevealDuration = stretched ? settings.streakRevealDuration : 0.0f;
		SetScaleAxes(simulation, emitter);
		simulation.sizeScale = GetSizeScale(emitter);
		simulation.burstFollowEmitterUntilBirth = settings.burstFollowEmitterUntilBirth ? 1u : 0u;
		return simulation;
	}

	bool SetCompute(const ParticleBuffers& buffers, std::uint8_t layer, std::uint8_t slot, Hakko::DataHub::DataBoxID simId)
	{
		if (layer >= Hakko::DataHub::LayerList.size() || slot >= RENDER_BUILTIN_PRECOMPUTE_MAX) { return false; }

		Hakko::DataHub::RTB_ActionCompute& action = Hakko::DataHub::LayerList[layer].actionPreComputes[slot];
		const bool isBurst = buffers.counterCount != 0;
		const Hakko::DataHub::CSBufferID particleID = buffers.bufferCount != 0 ? Hakko::DataHub::GetComputeBufferId(buffers.name) : 0;
		const Hakko::DataHub::CSBufferID counterID = isBurst ? Hakko::DataHub::GetComputeBufferId(buffers.counterName) : 0;
		const Hakko::DataHub::CSBufferID birthID = isBurst && buffers.birthCount != 0 ? Hakko::DataHub::GetComputeBufferId(buffers.birthName) : 0;
		// 등록 실패는 RegisterShaders가 이미 남겼다.
		const Hakko::DataHub::ShaderID shaderID = HakkoResources::FindShader(MakeShaderPath(isBurst ? BurstShaderFileName : ContinuousShaderFileName));
		if (particleID == 0 || (isBurst && (counterID == 0 || birthID == 0)) || shaderID == 0 || simId == 0)
		{
			action.csId = 0;
			return false;
		}

		action.csId = shaderID;
		action.dispatchX = buffers.bufferCount / ThreadGroupSize;
		action.dispatchY = 1;
		action.dispatchZ = 1;
		action.reads.fill({});
		action.writes.fill({});
		action.writes[0] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, particleID };
		if (isBurst)
		{
			action.writes[1] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, counterID };
			action.reads[0] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, birthID };
		}

		// 같은 칸을 지난 프레임에 털 계산이 썼을 수 있어 다른 확장 칸의 타입도 비운다.
		action.extDataBoxTypeIds.fill(0);
		Hakko::DataHub::SetActionDataType(action, ComputeSimSlot, Hakko::DataHub::DataBoxCustomizer::GetTypeId<DtB_ParticleSim>());
		action.extDataBoxIds.fill(0);
		action.extDataBoxIds[ComputeSimSlot] = simId;
		return true;
	}

	bool SendDraw(const ParticleBuffers& buffers, ParticleBlendMode blendMode, Hakko::DataHub::TexPropID texturePropID, std::uint16_t depth, std::uint8_t layer)
	{
		if (buffers.bufferCount == 0) { return false; }
		const Hakko::DataHub::CSBufferID particleID = Hakko::DataHub::GetComputeBufferId(buffers.name);
		// 등록 실패는 RegisterShaders가 이미 남겼다.
		const Hakko::DataHub::DrawPropID drawProp = Hakko::DataHub::GetDrawPropId(blendMode == ParticleBlendMode::Lit ? LitDrawPropName : AdditiveDrawPropName);
		if (particleID == 0 || drawProp == 0) { return false; }

		// 입자 하나가 사각형 인스턴스 하나다. 입자 버퍼는 요청의 칸 2로 가며 VS가 DRAW_BUFFER(2)로 읽는다.
		Hakko::DataHub::RTB_DrawTP request{};
		request.depth = depth;
		request.drawProp = drawProp;
		request.texProp = texturePropID;
		request.instanceCount = static_cast<std::uint16_t>(buffers.bufferCount);
		request.meshId = RESERVED_MESH_QUAD_ID;
		request.bufferId = particleID;
		Hakko::DataHub::SendRTB(request, layer);
		return true;
	}
}
