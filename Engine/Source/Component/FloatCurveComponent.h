#pragma once

#include "Component.h"
#include "Core/Math/FloatCurve.h"

#include <string>
#include <string_view>
#include <vector>

class Component;
template <typename Base> struct FieldInfo;

/**
 * 플레이 중 매 프레임 커브 값을 같은 객체의 컴포넌트 실수 필드 하나에 넣는다. 커브의 x는 재생 시각(초)이다.
 * 대상은 등록부의 타입 이름과 필드 이름으로 정한다. 찾지 못하거나 키가 틀리면 값을 넣지 않고 경고를 한 번 남긴다.
 */
class FloatCurveComponent : public Component
{
	// 생성
public:
	FloatCurveComponent();

	// 커브
public:
	const std::vector<Vector2>& GetKeys() const { return curve.keys; }

	/** 모든 수가 유한할 때만 받는다. 아니면 기존 값을 유지하고 false를 반환한다. 키 순서는 재생할 때 검사한다. */
	bool SetKeys(std::vector<Vector2> newKeys);

	KeyInterpolation GetInterpolation() const { return curve.interpolation; }
	void SetInterpolation(KeyInterpolation value);

	/**
	 * true면 마지막 키 시각에 닿는 순간 0초로 돌아가므로 마지막 키는 한 바퀴의 끝을 표시한다.
	 * false면 마지막 키 값에서 멈춘다. 기본값은 true다.
	 */
	bool IsLooping() const { return looping; }
	void SetLooping(bool value);

private:
	FloatCurve curve;
	bool looping = true;

	// 대상
public:
	/** 같은 객체에서 찾을 컴포넌트의 등록 타입 이름이다. 그 타입의 파생 타입도 찾는다. 예: "PointLightComponent" */
	const std::string& GetTargetComponent() const { return targetComponent; }
	void SetTargetComponent(std::string value);

	/** 대상 컴포넌트의 실수 필드 이름이다. 부모 타입에 등록된 필드도 찾는다. 예: "intensity" */
	const std::string& GetTargetField() const { return targetField; }
	void SetTargetField(std::string value);

private:
	/** 대상 컴포넌트와 그 실수 필드를 찾는다. 못 찾으면 이유를 남기고 nullptr를 반환한다. */
	const FieldInfo<Component>* FindTargetField(Component*& outTarget);

	std::string targetComponent;
	std::string targetField;

	// 갱신
public:
	/** 재생 시각을 deltaTime(초)만큼 진행하고 그 시각의 커브 값을 대상 필드에 넣는다. */
	void Tick(float deltaTime) override;

private:
	/** 아직 남기지 않았으면 경고를 한 번 남긴다. 설정 setter가 다시 남길 수 있게 되돌린다. */
	void ReportProblem(std::string_view message);

	// 재생 시각(초). 0부터 시작하며 플레이 World는 편집 World의 복사본이라 플레이마다 0이다.
	float currentTime = 0.0f;
	bool hasReportedProblem = false;
};
