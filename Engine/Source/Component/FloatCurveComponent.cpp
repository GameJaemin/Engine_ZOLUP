#include "FloatCurveComponent.h"

#include "Reflection/TypeRegistry.h"
#include "Core/Log.h"
#include "GameObject.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <variant>

FloatCurveComponent::FloatCurveComponent()
{
	primaryTick.canEverTick = true;
}

bool FloatCurveComponent::SetKeys(std::vector<Vector2> newKeys)
{
	for (const Vector2& key : newKeys)
	{
		if (!std::isfinite(key.x) || !std::isfinite(key.y)) { return false; }
	}

	curve.keys = std::move(newKeys);
	hasReportedProblem = false;
	return true;
}

void FloatCurveComponent::SetInterpolation(KeyInterpolation value)
{
	curve.interpolation = value;
	hasReportedProblem = false;
}

void FloatCurveComponent::SetLooping(bool value)
{
	looping = value;
	hasReportedProblem = false;
}

void FloatCurveComponent::SetTargetComponent(std::string value)
{
	targetComponent = std::move(value);
	hasReportedProblem = false;
}

void FloatCurveComponent::SetTargetField(std::string value)
{
	targetField = std::move(value);
	hasReportedProblem = false;
}

const FieldInfo<Component>* FloatCurveComponent::FindTargetField(Component*& outTarget)
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return nullptr; }

	const TypeInfo<Component>* type = TypeRegistry<Component>::Get().FindByName(targetComponent);
	if (type == nullptr) { ReportProblem("Target Component에 적은 이름의 컴포넌트 타입이 등록되어 있지 않다."); return nullptr; }

	const FieldInfo<Component>* field = TypeRegistry<Component>::FindField(*type, targetField);
	if (field == nullptr || !std::holds_alternative<float>(field->valuePrototype))
	{
		ReportProblem("Target Component 타입에 Target Field 이름의 실수 필드가 없다.");
		return nullptr;
	}

	for (const std::unique_ptr<Component>& component : owner->GetComponents())
	{
		if (component.get() != this && type->isInstance(*component))
		{
			outTarget = component.get();
			return field;
		}
	}

	ReportProblem("같은 객체에 Target Component 타입의 컴포넌트가 없다.");
	return nullptr;
}

void FloatCurveComponent::Tick(float deltaTime)
{
	if (!curve.IsValid()) { ReportProblem("키가 없거나 키 시각이 뒤로 갈수록 커지지 않는다."); return; }

	// 반복이면 길이로 나눈 나머지로 처음부터 다시 재생하고, 아니면 마지막 키 시각에서 멈춘다.
	const float duration = curve.GetLastKeyInput();
	currentTime += deltaTime;
	if (looping && duration > 0.0f) { currentTime = std::fmod(currentTime, duration); }
	else { currentTime = std::min(currentTime, std::max(duration, 0.0f)); }

	// 대상 컴포넌트가 플레이 중에 지워질 수 있어 포인터를 보관하지 않고 매번 찾는다.
	Component* target = nullptr;
	const FieldInfo<Component>* field = FindTargetField(target);
	if (field == nullptr) { return; }

	// float로 정확히 담기게 대안 타입을 지정한다. 지정하지 않으면 bool이나 int 대안과 변환 후보가 겹칠 수 있다.
	const FieldValue value(std::in_place_type<float>, curve.Sample(currentTime));
	if (!field->set(*target, value))
	{
		ReportProblem("대상 필드가 커브 값을 거부했다. 값의 허용 범위를 확인한다.");
	}
}

void FloatCurveComponent::ReportProblem(std::string_view message)
{
	if (hasReportedProblem) { return; }

	hasReportedProblem = true;
	Log::Write(LogLevel::Warning, "FloatCurveComponent", message);
}
