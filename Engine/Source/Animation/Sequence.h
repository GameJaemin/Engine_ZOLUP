#pragma once

#include "Asset.h"
#include "Core/Math/FloatCurve.h"
#include "Core/Math/TransformCurve.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

class AnimationClip;

// 시퀀스의 시각은 모두 시퀀스 시작 기준 초다.

/** 같은 객체의 컴포넌트 실수 필드 하나를 바꾸는 키 목록이다. 대상은 FloatCurveComponent와 같은 규칙으로 찾는다. */
struct SequenceFloatTrack
{
	// 등록부의 컴포넌트 타입 이름. 파생 타입도 찾는다. 예: "SpotLightComponent"
	std::string targetComponent;
	// 실수 필드 이름. 부모 타입에 등록된 필드도 찾는다. 예: "intensity"
	std::string targetField;
	FloatCurve curve;
};

/** 이 시각부터 다음 키 전까지의 참 또는 거짓 값이다. 켜고 끄기와 보이기 키가 함께 쓴다. */
struct SequenceBoolKey
{
	float time = 0.0f;
	bool value = true;
};

/** 바인딩 객체의 AnimationComponent에 시각을 정해 줄 구간이다. */
struct SequenceAnimationSection
{
	// 시퀀스 시각. start < end다.
	float start = 0.0f;
	float end = 0.0f;
	// 클립의 "파일경로|하위이름" 경로. 파일에 적힌 값이다. 클립 파일은 바인딩 객체의 모델과 달라도 되며, 노드 이름으로 연결한다.
	std::string clip;
	// AssetManager::LoadSequence가 clip 경로로 한 번 불러 둔 클립. 에셋이라 바뀌지 않으며, 불러오지 못했으면 nullptr이고 그 구간은 건너뛴다.
	std::shared_ptr<const AnimationClip> clipAsset;
	// 클립 앞과 뒤에서 잘라 낼 길이(초). 둘 다 0 이상이다.
	float clipStartOffset = 0.0f;
	float clipEndOffset = 0.0f;
	// 클립 재생 속도 배율. 0보다 크다.
	float playRate = 1.0f;
	// true면 잘라 낸 클립 범위를 반복하고, false면 범위 끝 자세에서 멈춘다.
	bool looping = false;
	// true면 잘라 낸 클립 범위를 끝에서 앞으로 거꾸로 재생한다(Unreal bReverse). 반복과 멈춤은 뒤집기 전에 정한다.
	bool reverse = false;
};

/** Transform 키를 객체에 적용하는 방식이다. */
enum class SequenceTransformBlend
{
	// 키 값을 그대로 부모 기준 Transform으로 쓴다.
	Absolute,
	// 처음 재생할 때의 Transform에 위치는 더하고, 회전은 부모 기준으로 이어 돌리고, 크기는 축마다 곱한다.
	Relative,
};

/** 슬롯 하나와 그 슬롯에 연결된 객체에 쓸 트랙들이다. */
struct SequenceBinding
{
	// 시퀀스 안에서 겹치지 않는 이름. 재생기의 슬롯 표가 이 이름으로 객체를 연결한다.
	std::string slot;
	// 비어 있지 않으면 재생기가 Play에서 이 저장소 기준 경로(프리팹 또는 .gltf)로 객체를 만들어 슬롯에 쓰고, 멈출 때 지운다. 연결 칸은 쓰지 않는다.
	std::string spawn;
	// 키 값은 부모 기준 엔진 좌표계(왼손, cm)다. 없으면 Transform을 바꾸지 않는다.
	std::optional<TransformCurve> transform;
	// transform 키의 적용 방식. 파일의 transform.blend이며 없으면 Absolute다.
	SequenceTransformBlend transformBlend = SequenceTransformBlend::Absolute;
	std::vector<SequenceFloatTrack> floats;
	// 시각이 엄격히 커지는 순서다. 값은 GameObject::SetActive에 넣는다. 비어 있으면 켜고 끄지 않는다.
	std::vector<SequenceBoolKey> activeKeys;
	// 시각이 엄격히 커지는 순서다. true면 보임, false면 숨김이다(GameObject::SetHiddenInGame). 비어 있으면 바꾸지 않는다.
	std::vector<SequenceBoolKey> visibleKeys;
	// 시작 순서이며 서로 겹치지 않는다.
	std::vector<SequenceAnimationSection> animationSections;
};

/** 이 구간 동안 활성 카메라로 쓸 슬롯이다. */
struct SequenceCameraCut
{
	// start < end다.
	float start = 0.0f;
	float end = 0.0f;
	// bindings에 있는 슬롯 이름이다. 그 객체에 CameraComponent가 있는지는 재생할 때 검사한다.
	std::string slot;
};

/** 시퀀스 파일에 적힌 값 전체다. */
struct SequenceData
{
	// 길이(초). 0보다 크다.
	float duration = 0.0f;
	std::vector<SequenceBinding> bindings;
	// 시작 순서이며 서로 겹치지 않는다.
	std::vector<SequenceCameraCut> cameraCuts;
};

/** 시퀀스 파일(.sequence.json) 하나에서 만든 에셋이다. */
class Sequence : public Asset
{
public:
	/** 파일 이름에서 확장자를 뺀 UTF-8 이름, 저장소 루트 기준 UTF-8 상대 경로(구분자 /)와 검사를 통과한 값을 받는다. */
	Sequence(std::string newName, std::string newPath, SequenceData newData);

public:
	SequenceData data;
};
