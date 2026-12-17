#include "EngineComponentTypes.h"

#include "Animation/Sequence.h"
#include "Audio/AudioClip.h"
#include "Audio/SoundAttenuation.h"
#include "Component/AnimationComponent.h"
#include "Component/AudioComponent.h"
#include "Component/AudioListenerComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/CameraComponent.h"
#include "Component/CapsuleColliderComponent.h"
#include "Component/ColliderComponent.h"
#include "Component/Component.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/ExponentialHeightFogComponent.h"
#include "Component/FloatCurveComponent.h"
#include "Component/GravityComponent.h"
#include "Component/InputComponent.h"
#include "Component/KinematicCapsuleComponent.h"
#include "Component/LightComponent.h"
#include "Component/ParticleSystemComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/ReflectionCaptureComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Component/SequencePlayerComponent.h"
#include "Component/SkinComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SplineAnimateComponent.h"
#include "Component/SplineComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Component/WidgetComponent.h"
#include "Reflection/TypeRegistry.h"
// 에셋 참조 속성은 typeid로 에셋 타입을 구분하므로 전방 선언이 아닌 전체 정의가 필요하다. Model은 AssetManager.h에 있다.
#include "AssetManager.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/Material.h"
#include "Texture/Texture2D.h"
#include "Texture/TextureCube.h"
#include "UI/WidgetTree.h"
#include "Core/Log.h"
#include "Physics/CollisionProfile.h"

#include <array>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>

// 속성 표가 담을 수 있는 int로 컴포넌트 값을 바꿔 읽고 쓰는 함수들이다.
namespace
{
	/** 투영 모드를 int로 읽는다. 0은 Perspective, 1은 Orthographic이다. */
	int GetCameraProjectionMode(const CameraComponent& camera)
	{
		return static_cast<int>(camera.GetProjectionMode());
	}

	/** int 값을 투영 모드로 쓴다. SetProjectionMode는 값을 검사하지 않으므로 0과 1이 아니면 거부한다. */
	bool SetCameraProjectionMode(CameraComponent& camera, int value)
	{
		if (value != static_cast<int>(CameraProjectionMode::Perspective) && value != static_cast<int>(CameraProjectionMode::Orthographic)) { return false; }
		camera.SetProjectionMode(static_cast<CameraProjectionMode>(value));
		return true;
	}

	int GetCameraTonemapCurve(const CameraComponent& camera)
	{
		return static_cast<int>(camera.GetTonemapCurve());
	}

	/** int 값을 톤맵 곡선으로 쓴다. 범위 검사는 SetTonemapCurve가 한다. */
	bool SetCameraTonemapCurve(CameraComponent& camera, int value)
	{
		return camera.SetTonemapCurve(static_cast<TonemapCurve>(value));
	}

	/** 하늘빛 재료를 int로 읽는다. 0은 Cubemap, 1은 Color다. */
	int GetSkyLightSourceType(const SkyLightComponent& skyLight)
	{
		return static_cast<int>(skyLight.GetSourceType());
	}

	/** int 값을 하늘빛 재료로 쓴다. SetSourceType은 값을 검사하지 않으므로 0과 1이 아니면 거부한다. */
	bool SetSkyLightSourceType(SkyLightComponent& skyLight, int value)
	{
		if (value != static_cast<int>(SkyLightSourceType::Cubemap) && value != static_cast<int>(SkyLightSourceType::Color)) { return false; }
		skyLight.SetSourceType(static_cast<SkyLightSourceType>(value));
		return true;
	}

	/** 키 보간 방식을 int로 읽는다. 0은 Step, 1은 Linear다. */
	int GetCurveInterpolation(const FloatCurveComponent& curve)
	{
		return static_cast<int>(curve.GetInterpolation());
	}

	/** int 값을 키 보간 방식으로 쓴다. SetInterpolation은 값을 검사하지 않으므로 0과 1이 아니면 거부한다. */
	bool SetCurveInterpolation(FloatCurveComponent& curve, int value)
	{
		if (value != static_cast<int>(KeyInterpolation::Step) && value != static_cast<int>(KeyInterpolation::Linear)) { return false; }
		curve.SetInterpolation(static_cast<KeyInterpolation>(value));
		return true;
	}

	/** 경로 시간 방식을 int로 읽는다. 0은 Time, 1은 Speed다. */
	int GetSplineAnimateMethod(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetAnimationMethod());
	}

	/** int 값을 경로 시간 방식으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateMethod(SplineAnimateComponent& animate, int value)
	{
		if (value < static_cast<int>(SplineAnimateMethod::Time) || value > static_cast<int>(SplineAnimateMethod::Speed)) { return false; }
		animate.SetAnimationMethod(static_cast<SplineAnimateMethod>(value));
		return true;
	}

	/** 경로 Easing을 int로 읽는다. 0부터 None, EaseIn, EaseOut, EaseInOut이다. */
	int GetSplineAnimateEasing(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetEasing());
	}

	/** int 값을 경로 Easing으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateEasing(SplineAnimateComponent& animate, int value)
	{
		if (value < static_cast<int>(SplineAnimateEasingMode::None) || value > static_cast<int>(SplineAnimateEasingMode::EaseInOut)) { return false; }
		animate.SetEasing(static_cast<SplineAnimateEasingMode>(value));
		return true;
	}

	/** 경로 반복 방식을 int로 읽는다. 0부터 Once, Loop, LoopEaseInOnce, PingPong이다. */
	int GetSplineAnimateLoop(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetLoop());
	}

	/** int 값을 경로 반복 방식으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateLoop(SplineAnimateComponent& animate, int value)
	{
		if (value < static_cast<int>(SplineAnimateLoopMode::Once) || value > static_cast<int>(SplineAnimateLoopMode::PingPong)) { return false; }
		animate.SetLoop(static_cast<SplineAnimateLoopMode>(value));
		return true;
	}

	/** 경로 회전 기준을 int로 읽는다. 0부터 None, SplineElement, SplineObject, World다. */
	int GetSplineAnimateAlignment(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetAlignment());
	}

	/** int 값을 경로 회전 기준으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateAlignment(SplineAnimateComponent& animate, int value)
	{
		if (value < static_cast<int>(SplineAnimateAlignmentMode::None) || value > static_cast<int>(SplineAnimateAlignmentMode::World)) { return false; }
		animate.SetAlignment(static_cast<SplineAnimateAlignmentMode>(value));
		return true;
	}

	/** int가 객체 축 열거형 범위 안인지 본다. 0부터 XAxis, YAxis, ZAxis, NegativeXAxis, NegativeYAxis, NegativeZAxis다. */
	bool IsSplineAnimateAlignAxis(int value)
	{
		return value >= static_cast<int>(SplineAnimateAlignAxis::XAxis) && value <= static_cast<int>(SplineAnimateAlignAxis::NegativeZAxis);
	}

	/** 맞춘 방향을 향할 객체 축을 int로 읽는다. */
	int GetSplineAnimateForwardAxis(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetObjectForwardAxis());
	}

	/** int 값을 맞춘 방향을 향할 객체 축으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateForwardAxis(SplineAnimateComponent& animate, int value)
	{
		if (!IsSplineAnimateAlignAxis(value)) { return false; }
		animate.SetObjectForwardAxis(static_cast<SplineAnimateAlignAxis>(value));
		return true;
	}

	/** 맞춘 위쪽을 향할 객체 축을 int로 읽는다. */
	int GetSplineAnimateUpAxis(const SplineAnimateComponent& animate)
	{
		return static_cast<int>(animate.GetObjectUpAxis());
	}

	/** int 값을 맞춘 위쪽을 향할 객체 축으로 쓴다. 범위 밖이면 거부한다. */
	bool SetSplineAnimateUpAxis(SplineAnimateComponent& animate, int value)
	{
		if (!IsSplineAnimateAlignAxis(value)) { return false; }
		animate.SetObjectUpAxis(static_cast<SplineAnimateAlignAxis>(value));
		return true;
	}

	/** 메시 노드 번호를 int로 읽는다. */
	int GetSkinNodeIndex(const SkinComponent& skin)
	{
		return static_cast<int>(skin.GetNodeIndex());
	}

	/** int 값을 메시 노드 번호로 쓴다. 음수는 size_t로 바꾸면 아주 큰 번호가 되므로 거부한다. */
	bool SetSkinNodeIndex(SkinComponent& skin, int value)
	{
		if (value < 0) { return false; }
		skin.SetNodeIndex(static_cast<std::size_t>(value));
		return true;
	}

	/** 콜라이더의 프리셋 이름을 읽는다. 채널이나 응답을 직접 고쳤으면 Custom이다. */
	std::string GetColliderPreset(const ColliderComponent& collider)
	{
		return std::string(collider.GetCollisionPresetName());
	}

	/**
	 * 프리셋 이름을 쓴다. Custom이면 값은 customCollision이 채우므로 그대로 둔다.
	 * 없는 프리셋이면 경고하고 채널 WorldStatic과 모든 칸의 채널 기본 응답으로 된 Custom으로 바꾼다.
	 */
	bool SetColliderPreset(ColliderComponent& collider, const std::string& name)
	{
		if (name == CustomCollisionPresetName) { return true; }
		if (collider.SetCollisionPreset(name)) { return true; }

		Log::Write(LogLevel::Warning, "Collision", std::format("Collision preset {} is not found, using Custom", name));
		collider.SetCustomCollision(CollisionChannel::WorldStatic, {});
		return true;
	}

	/**
	 * Custom이면 [채널, 칸, 응답, 칸, 응답, ...]으로 읽고, 프리셋을 쓰면 빈 목록이다.
	 * 칸과 응답 짝은 채널 기본 응답과 다른 칸만 담는다. 값은 CollisionChannel과 CollisionResponse의 번호다.
	 */
	std::vector<int> GetColliderCustomCollision(const ColliderComponent& collider)
	{
		if (collider.GetCollisionPresetName() != CustomCollisionPresetName) { return {}; }

		const CollisionProfile& profile = CollisionProfile::Get();
		std::vector<int> values{ static_cast<int>(collider.GetCollisionChannel()) };
		for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
		{
			const CollisionChannel channel = static_cast<CollisionChannel>(index);
			if (!profile.IsChannelDefined(channel)) { continue; }

			const CollisionResponse response = collider.GetResponseToChannel(channel);
			if (response == profile.GetDefaultResponse(channel)) { continue; }

			values.push_back(static_cast<int>(index));
			values.push_back(static_cast<int>(response));
		}
		return values;
	}

	/**
	 * GetColliderCustomCollision의 목록을 쓴다. 빈 목록이면 프리셋을 쓰는 콜라이더라 아무것도 하지 않는다.
	 * 정의되지 않은 채널은 경고하고 WorldStatic을, 정의되지 않은 칸의 응답은 경고하고 건너뛴다.
	 * 짝이 맞지 않거나 칸 번호나 응답이 범위 밖이면 거부한다.
	 */
	bool SetColliderCustomCollision(ColliderComponent& collider, const std::vector<int>& values)
	{
		if (values.empty()) { return true; }
		if (values.size() % 2 == 0) { return false; }

		// 1바이트 열거형으로 바꾸면 256 이상의 값이 유효한 번호로 잘리므로 먼저 범위를 본다.
		auto isChannelIndex = [](int value) { return value >= 0 && value < static_cast<int>(MaxCollisionChannelCount); };
		auto isResponse = [](int value) { return value >= 0 && value <= static_cast<int>(CollisionResponse::Block); };

		const CollisionProfile& profile = CollisionProfile::Get();
		if (!isChannelIndex(values[0])) { return false; }
		CollisionChannel channel = static_cast<CollisionChannel>(values[0]);
		if (!profile.IsChannelDefined(channel))
		{
			Log::Write(LogLevel::Warning, "Collision", std::format("Collision channel {} is not defined, using WorldStatic", values[0]));
			channel = CollisionChannel::WorldStatic;
		}

		std::vector<ChannelResponse> customResponses;
		for (std::size_t index = 1; index < values.size(); index += 2)
		{
			if (!isChannelIndex(values[index]) || !isResponse(values[index + 1])) { return false; }

			const CollisionChannel responseChannel = static_cast<CollisionChannel>(values[index]);
			if (!profile.IsChannelDefined(responseChannel))
			{
				Log::Write(LogLevel::Warning, "Collision", std::format("Response to undefined collision channel {} is ignored", values[index]));
				continue;
			}
			customResponses.push_back({ responseChannel, static_cast<CollisionResponse>(values[index + 1]) });
		}

		collider.SetCustomCollision(channel, customResponses);
		return true;
	}

	/** 캡처 해상도를 int로 읽는다. 상한이 4096이라 int 범위를 넘지 않는다. */
	int GetCaptureWidth(const SceneCapture2DComponent& capture)
	{
		return static_cast<int>(capture.GetWidth());
	}

	/** int 값을 캡처 너비로 쓴다. 0 이하는 부호 없는 값으로 바꾸기 전에 거부한다. */
	bool SetCaptureWidth(SceneCapture2DComponent& capture, int value)
	{
		return value > 0 && capture.SetWidth(static_cast<std::uint32_t>(value));
	}

	int GetCaptureHeight(const SceneCapture2DComponent& capture)
	{
		return static_cast<int>(capture.GetHeight());
	}

	bool SetCaptureHeight(SceneCapture2DComponent& capture, int value)
	{
		return value > 0 && capture.SetHeight(static_cast<std::uint32_t>(value));
	}

	/** 감쇠 최소 거리를 x, 최대 거리를 y로 읽는다. 단위는 cm다. */
	Vector2 GetAudioAttenuationDistances(const AudioComponent& audio)
	{
		const SoundAttenuation& attenuation = audio.GetAttenuation();
		return Vector2{ attenuation.minDistanceCm, attenuation.maxDistanceCm };
	}

	/** x를 최소 거리, y를 최대 거리로 함께 검사하고 설정한다. 최대 거리 볼륨은 유지한다. */
	bool SetAudioAttenuationDistances(AudioComponent& audio, const Vector2& value)
	{
		SoundAttenuation attenuation = audio.GetAttenuation();
		attenuation.minDistanceCm = value.x;
		attenuation.maxDistanceCm = value.y;
		return audio.SetAttenuation(attenuation);
	}

	float GetAudioMinDistance(const AudioComponent& audio)
	{
		return audio.GetAttenuation().minDistanceCm;
	}

	/** 현재 최대 거리와 함께 검사하고 최소 거리만 바꾼다. */
	bool SetAudioMinDistance(AudioComponent& audio, float value)
	{
		SoundAttenuation attenuation = audio.GetAttenuation();
		attenuation.minDistanceCm = value;
		return audio.SetAttenuation(attenuation);
	}

	float GetAudioMaxDistance(const AudioComponent& audio)
	{
		return audio.GetAttenuation().maxDistanceCm;
	}

	/**
	 * 현재 최소 거리와 함께 검사하고 최대 거리만 바꾼다. Inspector 드래그용이라 0보다 크고 최소 거리 이하인 값은 최소 거리 + 1cm로 올린다.
	 * 0에서 끌어 올릴 때 작은 값이 매번 거부되어 0에 멈추지 않게 하기 위해서다. 0(무음 없음)으로 되돌리려면 0을 직접 입력한다.
	 */
	bool SetAudioMaxDistance(AudioComponent& audio, float value)
	{
		SoundAttenuation attenuation = audio.GetAttenuation();
		attenuation.maxDistanceCm = value > 0.0f && value <= attenuation.minDistanceCm ? attenuation.minDistanceCm + 1.0f : value;
		return audio.SetAttenuation(attenuation);
	}

	float GetAudioVolumeAtMaxDistance(const AudioComponent& audio)
	{
		return audio.GetAttenuation().volumeAtMaxDistance;
	}

	/** 현재 거리 값을 유지하고 최대 거리 볼륨만 바꾼다. */
	bool SetAudioVolumeAtMaxDistance(AudioComponent& audio, float value)
	{
		SoundAttenuation attenuation = audio.GetAttenuation();
		attenuation.volumeAtMaxDistance = value;
		return audio.SetAttenuation(attenuation);
	}
}

bool RegisterEngineComponentTypes(TypeRegistry<Component>& registry)
{
	if (registry.Register<TransformComponent, Component>("TransformComponent", { .description = "부모 기준(부모가 없으면 월드) 위치, 회전, 크기를 정한다." }) == nullptr) { return false; }
	if (!registry.AddField<TransformComponent>("position", &TransformComponent::GetPosition, &TransformComponent::SetPosition, { .dragSpeed = 1.0f })) { return false; }
	// 저장과 Play 복제는 내부 값인 쿼터니언을 그대로 옮기고, Inspector는 오일러 각으로 편집한다. 각도를 거쳐 저장하면 변환 오차가 생긴다.
	if (!registry.AddField<TransformComponent>("rotationQuaternion", &TransformComponent::GetRotationQuaternion, &TransformComponent::SetRotationQuaternion, { .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<TransformComponent>("rotation", &TransformComponent::GetRotation, &TransformComponent::SetRotation, { .dragSpeed = 0.5f }, true)) { return false; }
	if (!registry.AddField<TransformComponent>("scale", &TransformComponent::GetScale, &TransformComponent::SetScale, { .dragSpeed = 0.01f })) { return false; }

	if (registry.Register<CameraComponent, Component>("CameraComponent", { .description = "원근 또는 직교 카메라 설정을 담는다. 위치와 회전은 같은 객체의 TransformComponent를 따른다." }) == nullptr) { return false; }
	// 파일에는 정수로 저장하므로 0 Perspective, 1 Orthographic 순서가 파일 약속이다. 순서를 바꾸면 저장된 파일의 뜻이 바뀐다.
	// 투영 모드를 먼저 등록해 Inspector에서 모드를 바꾸면 바로 아래의 FOV와 직교 높이 행이 바뀌게 한다. 읽기는 이름으로 하므로 등록 순서는 파일 호환과 상관없다.
	if (!registry.AddField<CameraComponent>("projectionMode", &GetCameraProjectionMode, &SetCameraProjectionMode, { .enumNames = { "Perspective", "Orthographic" }, .category = "Projection" })) { return false; }
	if (!registry.AddField<CameraComponent>("verticalFovDegrees", &CameraComponent::GetVerticalFovDegrees, &CameraComponent::SetVerticalFovDegrees, { .displayName = "Vertical FOV (deg)", .dragSpeed = 0.5f, .minValue = 1.0f, .maxValue = 179.0f, .category = "Projection", .visibleWhen = FieldCondition{ "projectionMode", { static_cast<int>(CameraProjectionMode::Perspective) } } })) { return false; }
	if (!registry.AddField<CameraComponent>("orthographicHeight", &CameraComponent::GetOrthographicHeight, &CameraComponent::SetOrthographicHeight, { .displayName = "Orthographic Height (cm)", .dragSpeed = 10.0f, .minValue = 1.0f, .maxValue = FLT_MAX, .category = "Projection", .visibleWhen = FieldCondition{ "projectionMode", { static_cast<int>(CameraProjectionMode::Orthographic) } } })) { return false; }
	// near와 far는 0 < near < far를 함께 검사하므로, 저장과 Play 복제는 한 번에 쓰는 clipDistances로 하고 Inspector는 near와 far를 따로 편집한다.
	// SetClipDistances는 (near, far)와 Vector2 두 가지가 있어 Vector2를 받는 것을 지정한다.
	if (!registry.AddField<CameraComponent>("clipDistances", &CameraComponent::GetClipDistances, static_cast<bool (CameraComponent::*)(const Vector2&)>(&CameraComponent::SetClipDistances), { .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<CameraComponent>("nearClipDistance", &CameraComponent::GetNearClipDistance, &CameraComponent::SetNearClipDistance, { .displayName = "Near Clip (cm)", .dragSpeed = 0.1f, .minValue = 0.01f, .maxValue = FLT_MAX, .category = "Projection" }, true)) { return false; }
	if (!registry.AddField<CameraComponent>("farClipDistance", &CameraComponent::GetFarClipDistance, &CameraComponent::SetFarClipDistance, { .displayName = "Far Clip (cm)", .dragSpeed = 100.0f, .category = "Projection" }, true)) { return false; }
	if (!registry.AddField<CameraComponent>("saturation", &CameraComponent::GetSaturation, &CameraComponent::SetSaturation, { .displayName = "Saturation", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Post Process" })) { return false; }
	// 파일에는 정수로 저장하므로 TonemapCurve의 순서와 이름 목록의 순서가 같아야 한다.
	if (!registry.AddField<CameraComponent>("tonemapCurve", &GetCameraTonemapCurve, &SetCameraTonemapCurve, { .displayName = "Tonemap", .enumNames = { "ACES", "AgX", "Neutral", "GT", "Reinhard", "Clamp" }, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("exposure", &CameraComponent::GetExposure, &CameraComponent::SetExposure, { .displayName = "Exposure", .dragSpeed = 0.01f, .minValue = -10.0f, .maxValue = 10.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("contrast", &CameraComponent::GetContrast, &CameraComponent::SetContrast, { .displayName = "Contrast", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 3.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("vibrance", &CameraComponent::GetVibrance, &CameraComponent::SetVibrance, { .displayName = "Vibrance", .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("temperature", &CameraComponent::GetTemperature, &CameraComponent::SetTemperature, { .displayName = "Temperature", .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("tint", &CameraComponent::GetTint, &CameraComponent::SetTint, { .displayName = "Tint", .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("colorGain", &CameraComponent::GetColorGain, &CameraComponent::SetColorGain, { .displayName = "Color Gain", .isColor = true, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("shadows", &CameraComponent::GetShadows, &CameraComponent::SetShadows, { .displayName = "Shadows", .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("midtones", &CameraComponent::GetMidtones, &CameraComponent::SetMidtones, { .displayName = "Midtones", .isColor = true, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("highlights", &CameraComponent::GetHighlights, &CameraComponent::SetHighlights, { .displayName = "Highlights", .isColor = true, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("sharpness", &CameraComponent::GetSharpness, &CameraComponent::SetSharpness, { .displayName = "Sharpness", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("postProcessShaderPath", &CameraComponent::GetPostProcessShaderPath, &CameraComponent::SetPostProcessShaderPath, { .displayName = "Post Process Shader", .category = "Post Process" })) { return false; }
	if (!registry.AddField<CameraComponent>("postProcessParameters", &CameraComponent::GetPostProcessParameters, &CameraComponent::SetPostProcessParameters, { .displayName = "Post Process Parameters", .canResize = true, .category = "Post Process" })) { return false; }

	if (registry.Register<SceneCapture2DComponent, Component>("SceneCapture2DComponent", { .description = "같은 객체의 CameraComponent 시점으로 장면을 렌더 타깃에 그린다. CameraComponent가 함께 있어야 한다." }) == nullptr) { return false; }
	if (!registry.AddField<SceneCapture2DComponent>("width", &GetCaptureWidth, &SetCaptureWidth, { .displayName = "Width (px)", .dragSpeed = 1.0f, .minValue = 1.0f, .maxValue = 4096.0f })) { return false; }
	if (!registry.AddField<SceneCapture2DComponent>("height", &GetCaptureHeight, &SetCaptureHeight, { .displayName = "Height (px)", .dragSpeed = 1.0f, .minValue = 1.0f, .maxValue = 4096.0f })) { return false; }

	if (registry.Register<StaticMeshComponent, Component>("StaticMeshComponent", { .description = "메시를 그린다. 재질 슬롯을 덮어쓰지 않으면 메시에 지정된 그 슬롯의 재질을 쓴다." }) == nullptr) { return false; }
	if (!registry.AddField<StaticMeshComponent>("mesh", &StaticMeshComponent::GetStaticMesh, &StaticMeshComponent::SetStaticMesh)) { return false; }
	// 원소 번호가 재질 슬롯 번호다. 끝쪽의 덮어쓰지 않은 슬롯은 저장하지 않는다. 에디터는 메시 슬롯 이름과 함께 슬롯마다 줄을 그리는 전용 칸으로 보여 준다.
	if (!registry.AddField<StaticMeshComponent>("materials", &StaticMeshComponent::GetMaterials, &StaticMeshComponent::SetMaterials, { .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<StaticMeshComponent>("castShadow", &StaticMeshComponent::CastsShadow, &StaticMeshComponent::SetCastShadow, { .displayName = "Cast Shadow" })) { return false; }

	if (registry.Register<SkyboxComponent, Component>("SkyboxComponent", { .description = "World 배경으로 쓸 큐브 에셋 또는 큐브맵 6면을 지정한다." }) == nullptr) { return false; }
	if (!registry.AddField<SkyboxComponent>("enabled", &SkyboxComponent::IsEnabled, &SkyboxComponent::SetEnabled)) { return false; }
	// 지정하면 아래 6면보다 우선한다.
	if (!registry.AddField<SkyboxComponent>("cubemap", &SkyboxComponent::GetCubemap, &SkyboxComponent::SetCubemap)) { return false; }

	// 면마다 에셋 참조 속성 하나로 등록한다.
	struct SkyboxFaceField { const char* name; SkyboxFace face; };
	constexpr std::array<SkyboxFaceField, 6> skyboxFaceFields = { {
		{ "facePositiveX", SkyboxFace::PositiveX }, { "faceNegativeX", SkyboxFace::NegativeX },
		{ "facePositiveY", SkyboxFace::PositiveY }, { "faceNegativeY", SkyboxFace::NegativeY },
		{ "facePositiveZ", SkyboxFace::PositiveZ }, { "faceNegativeZ", SkyboxFace::NegativeZ } } };
	for (const SkyboxFaceField& faceField : skyboxFaceFields)
	{
		const SkyboxFace face = faceField.face;
		const bool added = registry.AddField<SkyboxComponent>(faceField.name,
			[face](const SkyboxComponent& skybox) { return skybox.GetFace(face); },
			[face](SkyboxComponent& skybox, const std::shared_ptr<const Texture2D>& texture) { return skybox.SetFace(face, texture); });
		if (!added) { return false; }
	}

	if (registry.Register<SkyLightComponent, Component>("SkyLightComponent", { .description = "환경 큐브 또는 단색으로 장면 전체의 하늘빛 반사와 확산(IBL)을 정한다. World에서 켜진 첫 컴포넌트만 쓴다." }) == nullptr) { return false; }
	if (!registry.AddField<SkyLightComponent>("enabled", &SkyLightComponent::IsEnabled, &SkyLightComponent::SetEnabled)) { return false; }
	if (!registry.AddField<SkyLightComponent>("sourceType", &GetSkyLightSourceType, &SetSkyLightSourceType, { .enumNames = { "Cubemap", "Color" } })) { return false; }
	// 모드마다 한쪽 값만 쓰므로 고른 모드의 값만 보인다. 숨긴 값도 저장되어 모드를 되돌리면 그대로 쓴다.
	if (!registry.AddField<SkyLightComponent>("cubemap", &SkyLightComponent::GetCubemap, &SkyLightComponent::SetCubemap, { .visibleWhen = FieldCondition{ "sourceType", { static_cast<int>(SkyLightSourceType::Cubemap) } } })) { return false; }
	if (!registry.AddField<SkyLightComponent>("color", &SkyLightComponent::GetColor, &SkyLightComponent::SetColor, { .isColor = true, .visibleWhen = FieldCondition{ "sourceType", { static_cast<int>(SkyLightSourceType::Color) } } })) { return false; }
	if (!registry.AddField<SkyLightComponent>("intensity", &SkyLightComponent::GetIntensity, &SkyLightComponent::SetIntensity, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }

	if (registry.Register<ReflectionCaptureComponent, Component>("ReflectionCaptureComponent", { .description = "상자 범위 안에서만 쓰는 반사와 확산(IBL)을 정한다. 범위 밖은 SkyLightComponent를 쓴다." }) == nullptr) { return false; }
	if (!registry.AddField<ReflectionCaptureComponent>("enabled", &ReflectionCaptureComponent::IsEnabled, &ReflectionCaptureComponent::SetEnabled)) { return false; }
	if (!registry.AddField<ReflectionCaptureComponent>("cubemap", &ReflectionCaptureComponent::GetCubemap, &ReflectionCaptureComponent::SetCubemap)) { return false; }
	if (!registry.AddField<ReflectionCaptureComponent>("intensity", &ReflectionCaptureComponent::GetIntensity, &ReflectionCaptureComponent::SetIntensity, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<ReflectionCaptureComponent>("boxHalfExtents", &ReflectionCaptureComponent::GetBoxHalfExtents, &ReflectionCaptureComponent::SetBoxHalfExtents, { .displayName = "Box Half Extents (cm)", .dragSpeed = 1.0f })) { return false; }

	if (registry.Register<ExponentialHeightFogComponent, Component>("ExponentialHeightFogComponent", { .description = "높이가 올라갈수록 옅어지는 안개를 장면에 깐다. 기준 높이는 GameObject의 Y 위치다. World에서 켜진 첫 컴포넌트만 쓴다." }) == nullptr) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("enabled", &ExponentialHeightFogComponent::IsEnabled, &ExponentialHeightFogComponent::SetEnabled)) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("color", &ExponentialHeightFogComponent::GetColor, &ExponentialHeightFogComponent::SetColor, { .isColor = true })) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("density", &ExponentialHeightFogComponent::GetDensity, &ExponentialHeightFogComponent::SetDensity, { .dragSpeed = 0.001f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("heightFalloff", &ExponentialHeightFogComponent::GetHeightFalloff, &ExponentialHeightFogComponent::SetHeightFalloff, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("startDistance", &ExponentialHeightFogComponent::GetStartDistance, &ExponentialHeightFogComponent::SetStartDistance, { .displayName = "Start Distance (cm)", .dragSpeed = 10.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	// 0이면 끊는 거리가 없다.
	if (!registry.AddField<ExponentialHeightFogComponent>("cutoffDistance", &ExponentialHeightFogComponent::GetCutoffDistance, &ExponentialHeightFogComponent::SetCutoffDistance, { .displayName = "Cutoff Distance (cm)", .dragSpeed = 10.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<ExponentialHeightFogComponent>("maxOpacity", &ExponentialHeightFogComponent::GetMaxOpacity, &ExponentialHeightFogComponent::SetMaxOpacity, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }

	if (registry.Register<ParticleSystemComponent, Component>("ParticleSystemComponent", { .description = "객체 위치에서 파티클을 뿜는다. 불꽃, 먼지처럼 계속 나오는 효과나 스파크처럼 간격마다 터지는 효과에 쓴다." }) == nullptr) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("autoActivate", &ParticleSystemComponent::GetAutoActivate, &ParticleSystemComponent::SetAutoActivate, { .displayName = "Auto Activate" })) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("effect", &ParticleSystemComponent::GetEffect, &ParticleSystemComponent::SetEffect)) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("burstSource", &ParticleSystemComponent::GetBurstSource, &ParticleSystemComponent::SetBurstSource)) { return false; }
	// Burst 입자의 출발점 목록이다. 칸을 늘린 뒤 Hierarchy의 객체를 끌어 놓아 채운다.
	if (!registry.AddField<ParticleSystemComponent>("burstPoints", &ParticleSystemComponent::GetBurstPoints, &ParticleSystemComponent::SetBurstPoints, { .canResize = true })) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("floorBouncePlane", &ParticleSystemComponent::GetFloorBouncePlane, &ParticleSystemComponent::SetFloorBouncePlane, { .displayName = "Floor Bounce Plane" })) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("floorBounceRestitution", &ParticleSystemComponent::GetFloorBounceRestitution, &ParticleSystemComponent::SetFloorBounceRestitution, { .displayName = "Floor Bounce Restitution", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("floorBounceFriction", &ParticleSystemComponent::GetFloorBounceFriction, &ParticleSystemComponent::SetFloorBounceFriction, { .displayName = "Floor Bounce Friction (1/s)", .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<ParticleSystemComponent>("playAudioOnBurst", &ParticleSystemComponent::GetPlayAudioOnBurst, &ParticleSystemComponent::SetPlayAudioOnBurst, { .displayName = "Play Audio on Burst" })) { return false; }

	if (registry.Register<AnimationComponent, Component>("AnimationComponent", { .description = "클립 하나를 재생해 노드 객체의 Transform을 움직인다. 붙이기만 해서는 재생되지 않는다." }) == nullptr) { return false; }
	// 노드 배치표와 클립을 가진 모델이다. 원래 자세는 이 모델에서 계산하므로 따로 저장하지 않는다.
	if (!registry.AddField<AnimationComponent>("model", &AnimationComponent::GetModel, &AnimationComponent::SetModel)) { return false; }
	// 클립 노드 번호 순서의 노드 Transform 목록이다. 객체로 만들지 않은 뼈 노드는 가리키지 않는 원소다. 길이는 모델의 노드 수와 같다(모델이 Missing이면 저장된 그대로).
	if (!registry.AddField<AnimationComponent>("nodeTransforms", &AnimationComponent::GetNodeTransforms, &AnimationComponent::SetNodeTransforms, { .displayName = "Nodes" })) { return false; }

	if (registry.Register<AudioComponent, Component>("AudioComponent", { .description = "소속 객체 위치에서 클립을 3D로 재생한다. Auto Play를 켜면 플레이를 시작할 때 재생한다. 최대 거리가 0이면 멀어져도 무음이 되지 않는다. 최대 거리 볼륨을 주면 그 거리부터 그 크기를 유지한다." }) == nullptr) { return false; }
	if (!registry.AddField<AudioComponent>("clip", &AudioComponent::GetClip, &AudioComponent::SetClip)) { return false; }
	if (!registry.AddField<AudioComponent>("volume", &AudioComponent::GetVolume, &AudioComponent::SetVolume, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<AudioComponent>("pitch", &AudioComponent::GetPitch, &AudioComponent::SetPitch, { .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<AudioComponent>("looping", &AudioComponent::IsLooping, &AudioComponent::SetLooping)) { return false; }
	if (!registry.AddField<AudioComponent>("autoPlay", &AudioComponent::IsAutoPlay, &AudioComponent::SetAutoPlay, { .displayName = "Auto Play" })) { return false; }
	// 최소와 최대는 서로를 검사하므로 저장과 복원은 둘을 함께 담은 값 하나로 한다. CameraComponent의 clipDistances와 같다.
	if (!registry.AddField<AudioComponent>("attenuationDistances", &GetAudioAttenuationDistances, &SetAudioAttenuationDistances, { .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<AudioComponent>("minDistance", &GetAudioMinDistance, &SetAudioMinDistance, { .displayName = "Min Distance (cm)", .dragSpeed = 1.0f, .minValue = 1.0f, .maxValue = FLT_MAX }, true)) { return false; }
	if (!registry.AddField<AudioComponent>("maxDistance", &GetAudioMaxDistance, &SetAudioMaxDistance, { .displayName = "Max Distance (cm)", .dragSpeed = 10.0f, .minValue = 0.0f, .maxValue = FLT_MAX }, true)) { return false; }
	if (!registry.AddField<AudioComponent>("volumeAtMaxDistance", &GetAudioVolumeAtMaxDistance, &SetAudioVolumeAtMaxDistance, { .displayName = "Volume At Max Distance", .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
	if (registry.Register<AudioListenerComponent, Component>("AudioListenerComponent") == nullptr) { return false; }

	if (registry.Register<SkinComponent, Component>("SkinComponent", { .description = "같은 객체의 StaticMeshComponent가 그리는 스킨 메시를 뼈 포즈에 맞춰 휘게 한다." }) == nullptr) { return false; }
	if (!registry.AddField<SkinComponent>("model", &SkinComponent::GetModel, &SkinComponent::SetModel)) { return false; }
	// 프리팹 구조로 정해지는 번호라 Inspector에서는 읽기 전용이다. Play 복제와 저장은 set으로 그대로 옮긴다.
	if (!registry.AddField<SkinComponent>("nodeIndex", &GetSkinNodeIndex, &SetSkinNodeIndex, { .visibility = FieldVisibility::ReadOnly })) { return false; }
	if (!registry.AddField<SkinComponent>("animation", &SkinComponent::GetAnimation, &SkinComponent::SetAnimation)) { return false; }
	if (registry.Register<InputComponent, Component>("InputComponent") == nullptr) { return false; }

	if (registry.Register<GravityComponent, Component>("GravityComponent", { .description = "부모가 없는 객체를 자유낙하시킨다." }) == nullptr) { return false; }
	if (!registry.AddField<GravityComponent>("gravityEnabled", &GravityComponent::IsGravityEnabled, &GravityComponent::SetGravityEnabled)) { return false; }

	// 인스턴스 루트 표시는 Prefab 배치가 붙인다. 직접 붙이면 경로 없는 인스턴스가 되어 저장이 실패하고,
	// 떼면 저장할 때 인스턴스가 일반 객체로 풀리므로 Inspector에서 추가와 제거를 막는다.
	if (registry.Register<PrefabInstanceComponent, Component>("PrefabInstanceComponent", { .isInternal = true }) == nullptr) { return false; }
	// 인스턴스 루트의 원본 Prefab 경로다. 저장할 때 인스턴스를 다시 접는 데 쓰므로 편집 창에서는 읽기만 한다.
	if (!registry.AddField<PrefabInstanceComponent>("prefabPath", &PrefabInstanceComponent::GetPrefabPath, &PrefabInstanceComponent::SetPrefabPath, { .displayName = "Prefab", .visibility = FieldVisibility::ReadOnly })) { return false; }

	// 콜라이더 모양들은 부모 정보를 찾으므로 ColliderComponent를 먼저 등록한다. 충돌 설정 속성은 ColliderComponent에만 등록한다.
	if (registry.Register<ColliderComponent, Component>("ColliderComponent") == nullptr) { return false; }
	// 프리셋을 쓰면 이름과 빈 목록, Custom이면 Custom과 채널 및 다른 칸 목록을 저장한다. 두 setter는 서로의 값에 기대지 않아 읽는 순서와 상관없다.
	// Inspector는 콜라이더 전용 구역에서 드롭다운으로 편집하므로 속성 표에서는 숨긴다.
	if (!registry.AddField<ColliderComponent>("collisionPreset", &GetColliderPreset, &SetColliderPreset, { .displayName = "Collision Preset", .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<ColliderComponent>("customCollision", &GetColliderCustomCollision, &SetColliderCustomCollision, { .displayName = "Custom Collision", .visibility = FieldVisibility::Hidden })) { return false; }

	if (registry.Register<BoxColliderComponent, ColliderComponent>("BoxColliderComponent", { .description = "객체 원점 기준의 박스 모양 콜라이더다. 충돌 채널, 응답, 겹침 알림을 정한다." }) == nullptr) { return false; }
	// 객체 원점 기준의 박스 중심과 반크기다. 반크기는 setter가 양수만 받는다.
	if (!registry.AddField<BoxColliderComponent>("localCenter", &BoxColliderComponent::GetLocalCenter, &BoxColliderComponent::SetLocalCenter, { .displayName = "Center (cm)", .dragSpeed = 1.0f })) { return false; }
	if (!registry.AddField<BoxColliderComponent>("localHalfExtents", &BoxColliderComponent::GetLocalHalfExtents, &BoxColliderComponent::SetLocalHalfExtents, { .displayName = "Half Extents (cm)", .dragSpeed = 1.0f, .minValue = 0.1f, .maxValue = FLT_MAX })) { return false; }

	if (registry.Register<CapsuleColliderComponent, ColliderComponent>("CapsuleColliderComponent") == nullptr) { return false; }
	// 반지름과 중심에서 끝까지(반구 포함)의 거리다. setter가 서로의 값을 고치지 않아 읽는 순서와 상관없다.
	if (!registry.AddField<CapsuleColliderComponent>("radius", &CapsuleColliderComponent::GetRadius, &CapsuleColliderComponent::SetRadius, { .displayName = "Radius (cm)", .dragSpeed = 1.0f, .minValue = 0.1f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<CapsuleColliderComponent>("halfHeight", &CapsuleColliderComponent::GetHalfHeight, &CapsuleColliderComponent::SetHalfHeight, { .displayName = "Half Height (cm)", .dragSpeed = 1.0f, .minValue = 0.1f, .maxValue = FLT_MAX })) { return false; }

	if (registry.Register<KinematicCapsuleComponent, CapsuleColliderComponent>("KinematicCapsuleComponent", { .description = "코드가 Move로 옮기고 벽과 바닥에 막히는 캡슐 콜라이더다. 중력은 호출하는 쪽이 속도에 넣는다." }) == nullptr) { return false; }
	if (!registry.AddField<KinematicCapsuleComponent>("maxSlopeAngle", &KinematicCapsuleComponent::GetMaxSlopeAngle, &KinematicCapsuleComponent::SetMaxSlopeAngle, { .displayName = "Max Slope Angle (deg)", .dragSpeed = 0.5f, .minValue = 0.0f, .maxValue = 90.0f })) { return false; }
	if (!registry.AddField<KinematicCapsuleComponent>("maxStepHeight", &KinematicCapsuleComponent::GetMaxStepHeight, &KinematicCapsuleComponent::SetMaxStepHeight, { .displayName = "Max Step Height (cm)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<KinematicCapsuleComponent>("stickToFloorDistance", &KinematicCapsuleComponent::GetStickToFloorDistance, &KinematicCapsuleComponent::SetStickToFloorDistance, { .displayName = "Stick To Floor Distance (cm)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }

	if (registry.Register<RigidBodyComponent, Component>("RigidBodyComponent", { .description = "같은 객체의 콜라이더를 동적 바디로 물리 시뮬레이션한다. 콜라이더가 함께 있어야 한다." }) == nullptr) { return false; }
	if (!registry.AddField<RigidBodyComponent>("simulatePhysics", &RigidBodyComponent::IsSimulatingPhysics, &RigidBodyComponent::SetSimulatePhysics, { .displayName = "Simulate Physics" })) { return false; }

	// 조명 4종은 부모 정보를 찾으므로 LightComponent를 먼저 등록한다. 공통 속성은 LightComponent에만 등록한다.
	if (registry.Register<LightComponent, Component>("LightComponent") == nullptr) { return false; }
	if (!registry.AddField<LightComponent>("color", &LightComponent::GetColor, &LightComponent::SetColor, { .isColor = true })) { return false; }
	if (!registry.AddField<LightComponent>("intensity", &LightComponent::GetIntensity, &LightComponent::SetIntensity, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<LightComponent>("enabled", &LightComponent::IsEnabled, &LightComponent::SetEnabled)) { return false; }
	if (!registry.AddField<LightComponent>("castShadow", &LightComponent::CastsShadow, &LightComponent::SetCastShadow, { .displayName = "Cast Shadow" })) { return false; }

	if (registry.Register<DirectionalLightComponent, LightComponent>("DirectionalLightComponent", { .description = "객체의 전방 방향으로 장면 전체를 비추는 평행광이다. World에서 켜진 첫 컴포넌트만 쓴다." }) == nullptr) { return false; }

	if (registry.Register<PointLightComponent, LightComponent>("PointLightComponent", { .description = "객체 위치에서 사방으로 비추는 조명이다. 범위(cm)까지만 닿는다." }) == nullptr) { return false; }
	if (!registry.AddField<PointLightComponent>("rangeCm", &PointLightComponent::GetRange, &PointLightComponent::SetRange, { .displayName = "Range (cm)", .dragSpeed = 10.0f, .minValue = 1.0f, .maxValue = FLT_MAX })) { return false; }

	if (registry.Register<SpotLightComponent, LightComponent>("SpotLightComponent", { .description = "객체 위치에서 전방으로 원뿔 모양으로 비추는 조명이다." }) == nullptr) { return false; }
	if (!registry.AddField<SpotLightComponent>("rangeCm", &SpotLightComponent::GetRange, &SpotLightComponent::SetRange, { .displayName = "Range (cm)", .dragSpeed = 10.0f, .minValue = 1.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<SpotLightComponent>("outerConeAngleDegrees", &SpotLightComponent::GetOuterConeAngleDegrees, &SpotLightComponent::SetOuterConeAngleDegrees, { .displayName = "Outer Cone Angle (deg)", .dragSpeed = 0.5f, .minValue = 0.1f, .maxValue = 90.0f })) { return false; }


	if (registry.Register<FloatCurveComponent, Component>("FloatCurveComponent", { .description = "플레이 중 키 목록대로 같은 객체의 컴포넌트 실수 필드 하나를 바꾼다. 예: PointLightComponent의 intensity" }) == nullptr) { return false; }
	// 키 하나의 x는 재생 시각(초), y는 그 시각의 값이다. 순서 검사는 재생할 때 하므로 Inspector에서 키를 하나씩 늘려 갈 수 있다.
	if (!registry.AddField<FloatCurveComponent>("keys", &FloatCurveComponent::GetKeys, &FloatCurveComponent::SetKeys, { .displayName = "Keys (time s, value)", .canResize = true })) { return false; }
	if (!registry.AddField<FloatCurveComponent>("interpolation", &GetCurveInterpolation, &SetCurveInterpolation, { .enumNames = { "Step", "Linear" } })) { return false; }
	if (!registry.AddField<FloatCurveComponent>("looping", &FloatCurveComponent::IsLooping, &FloatCurveComponent::SetLooping)) { return false; }
	if (!registry.AddField<FloatCurveComponent>("targetComponent", &FloatCurveComponent::GetTargetComponent, &FloatCurveComponent::SetTargetComponent, { .displayName = "Target Component" })) { return false; }
	if (!registry.AddField<FloatCurveComponent>("targetField", &FloatCurveComponent::GetTargetField, &FloatCurveComponent::SetTargetField, { .displayName = "Target Field" })) { return false; }

	if (registry.Register<SequencePlayerComponent, Component>("SequencePlayerComponent", { .description = "시퀀스 파일을 재생해 Slots에 연결한 객체의 Transform, 실수 필드, 켜고 끄기를 바꾼다. Auto Play를 켜면 플레이를 시작할 때 재생한다. Slots는 창 > Sequence에서 연결한다." }) == nullptr) { return false; }
	// Slots보다 먼저 등록한다. 저장 값을 읽을 때 Slots 길이를 이 시퀀스의 슬롯 수로 검사한다.
	if (!registry.AddField<SequencePlayerComponent>("sequence", &SequencePlayerComponent::GetSequence, &SequencePlayerComponent::SetSequence)) { return false; }
	// 시퀀스 bindings 순서의 객체 목록이다. 슬롯 이름이 보이는 Sequence 창에서만 편집하도록 Inspector에서 숨긴다. 저장과 복제는 된다.
	if (!registry.AddField<SequencePlayerComponent>("bindings", &SequencePlayerComponent::GetBindings, &SequencePlayerComponent::SetBindings, { .displayName = "Slots", .visibility = FieldVisibility::Hidden })) { return false; }
	if (!registry.AddField<SequencePlayerComponent>("autoPlay", &SequencePlayerComponent::IsAutoPlay, &SequencePlayerComponent::SetAutoPlay, { .displayName = "Auto Play" })) { return false; }

	if (registry.Register<SplineComponent, Component>("SplineComponent", { .description = "점 객체 목록을 순서대로 지나는 경로다. 점 객체를 Hierarchy에서 Points 칸으로 끌어 놓는다." }) == nullptr) { return false; }
	// 경로 순서의 점 목록이다. 칸을 늘린 뒤 Hierarchy의 객체를 끌어 놓아 채운다.
	if (!registry.AddField<SplineComponent>("points", &SplineComponent::GetPoints, &SplineComponent::SetPoints, { .canResize = true })) { return false; }

	if (registry.Register<SplineAnimateComponent, Component>("SplineAnimateComponent", { .description = "플레이 중 SplineComponent 경로를 따라 객체를 옮긴다. 빛, 파티클 같은 컴포넌트와 같은 객체에 붙인다." }) == nullptr) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("spline", &SplineAnimateComponent::GetSpline, &SplineAnimateComponent::SetSpline)) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("animationMethod", &GetSplineAnimateMethod, &SetSplineAnimateMethod, { .enumNames = { "Time", "Speed" } })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("duration", &SplineAnimateComponent::GetDuration, &SplineAnimateComponent::SetDuration, { .displayName = "Duration (s)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("maxSpeed", &SplineAnimateComponent::GetMaxSpeed, &SplineAnimateComponent::SetMaxSpeed, { .displayName = "Max Speed (cm/s)", .dragSpeed = 1.0f, .minValue = 0.01f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("easing", &GetSplineAnimateEasing, &SetSplineAnimateEasing, { .enumNames = { "None", "EaseIn", "EaseOut", "EaseInOut" } })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("loop", &GetSplineAnimateLoop, &SetSplineAnimateLoop, { .enumNames = { "Once", "Loop", "LoopEaseInOnce", "PingPong" } })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("startOffset", &SplineAnimateComponent::GetStartOffset, &SplineAnimateComponent::SetStartOffset, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("autoPlay", &SplineAnimateComponent::IsAutoPlay, &SplineAnimateComponent::SetAutoPlay)) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("alignment", &GetSplineAnimateAlignment, &SetSplineAnimateAlignment, { .enumNames = { "None", "SplineElement", "SplineObject", "World" } })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("objectForwardAxis", &GetSplineAnimateForwardAxis, &SetSplineAnimateForwardAxis, { .enumNames = { "XAxis", "YAxis", "ZAxis", "NegativeXAxis", "NegativeYAxis", "NegativeZAxis" } })) { return false; }
	if (!registry.AddField<SplineAnimateComponent>("objectUpAxis", &GetSplineAnimateUpAxis, &SetSplineAnimateUpAxis, { .enumNames = { "XAxis", "YAxis", "ZAxis", "NegativeXAxis", "NegativeYAxis", "NegativeZAxis" } })) { return false; }

	if (registry.Register<WidgetComponent, Component>("WidgetComponent", { .description = "플레이 중 UI 파일의 위젯을 객체 위치에 맞춰 화면에 띄운다. 이름표나 머리 위 표시에 쓴다. HUD 아래에 그려지고 클릭은 받지 않는다." }) == nullptr) { return false; }
	if (!registry.AddField<WidgetComponent>("enabled", &WidgetComponent::IsEnabled, &WidgetComponent::SetEnabled)) { return false; }
	if (!registry.AddField<WidgetComponent>("widgetTree", &WidgetComponent::GetWidgetTree, &WidgetComponent::SetWidgetTree, { .displayName = "Widget" })) { return false; }
	if (!registry.AddField<WidgetComponent>("offset", &WidgetComponent::GetOffset, &WidgetComponent::SetOffset, { .displayName = "Offset (cm)", .dragSpeed = 1.0f })) { return false; }
	if (!registry.AddField<WidgetComponent>("drawSize", &WidgetComponent::GetDrawSize, &WidgetComponent::SetDrawSize, { .displayName = "Draw Size (0 = desired)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
	if (!registry.AddField<WidgetComponent>("pivot", &WidgetComponent::GetPivot, &WidgetComponent::SetPivot, { .dragSpeed = 0.01f })) { return false; }

	return true;
}
