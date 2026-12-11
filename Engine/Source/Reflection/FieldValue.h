#pragma once

#include "AssetReference.h"
#include "Component/ComponentReference.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Margin.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

// 값 하나다. 목록의 원소가 될 수 있는 종류다.
using FieldScalar = std::variant<bool, int, float, Vector2, Vector3, EulerAngles, Quaternion, Transform, Margin, AssetReference, ComponentReference, std::string>;

/** 값 하나의 목록이다. 원소는 다시 목록이 될 수 없다(중첩 배열은 지원하지 않는다). */
struct FieldList
{
	std::vector<FieldScalar> elements;
};

// 속성 값 하나를 담는다. 값 하나이거나 목록이다. 앞쪽 종류는 FieldScalar와 같은 순서로 둔다.
using FieldValue = std::variant<bool, int, float, Vector2, Vector3, EulerAngles, Quaternion, Transform, Margin, AssetReference, ComponentReference, std::string, FieldList>;

static_assert(std::variant_size_v<FieldValue> == std::variant_size_v<FieldScalar> + 1, "FieldValue must list every FieldScalar type plus FieldList.");

/**
 * 두 속성 값이 같은 종류이고 같은 값이면 true를 반환한다. 수는 == 로 정확히 비교한다(오차 허용 없음).
 * 에셋 참조는 같은 타입의 같은 에셋 객체인지, 컴포넌트 참조는 같은 객체 ID와 컴포넌트 타입인지, 목록은 길이와 원소가 차례로 같은지 본다.
 */
bool AreFieldValuesEqual(const FieldValue& a, const FieldValue& b);

// Value가 shared_ptr<const T>이고 T가 Asset을 상속하면 true다. 이런 getter와 setter는 AssetReference로 감싸 등록한다.
// Asset 상속 여부와 typeid를 판단하므로, 호출하는 곳에서 에셋 타입의 전체 정의가 보여야 한다.
template <typename Value>
inline constexpr bool IsAssetPointer = false;

template <typename AssetType>
inline constexpr bool IsAssetPointer<std::shared_ptr<const AssetType>> = std::is_base_of_v<Asset, AssetType>;

// Value가 std::vector면 true다. 이런 getter와 setter는 FieldList로 감싸 등록한다.
template <typename Value>
inline constexpr bool IsFieldVector = false;

template <typename Element>
inline constexpr bool IsFieldVector<std::vector<Element>> = true;

// vector면 원소 타입, 아니면 Value 자신이다. vector가 아닐 때도 원소 타입을 계산할 수 있어야 해서 따로 둔다.
template <typename Value>
struct FieldElementOf { using Type = Value; };

template <typename Element>
struct FieldElementOf<std::vector<Element>> { using Type = Element; };

// 객체의 값 타입을 속성 표에 담을 때의 타입이다. 에셋 포인터는 AssetReference, 컴포넌트 포인터는 ComponentReference, 그 밖은 그대로다.
template <typename Value>
using FieldStoredType = std::conditional_t<IsAssetPointer<Value>, AssetReference,
	std::conditional_t<IsComponentPointer<Value>, ComponentReference, Value>>;

// Value가 Variant의 대안 타입 중 하나와 정확히 같으면 true다.
template <typename Value, typename Variant>
inline constexpr bool IsVariantAlternative = false;

template <typename Value, typename... Types>
inline constexpr bool IsVariantAlternative<Value, std::variant<Types...>> = (std::is_same_v<Value, Types> || ...);

// Value가 FieldValue에 담을 수 있는 타입 중 하나와 정확히 같으면 true다.
template <typename Value>
inline constexpr bool IsFieldValueType = IsVariantAlternative<Value, FieldValue>;

/** value 안의 실수가 모두 유한하면 true를 반환한다. bool, int, 문자열처럼 실수가 없는 값은 항상 true다. */
template <typename Value>
bool IsFiniteFieldValue(const Value& value)
{
	if constexpr (std::is_same_v<Value, float>) { return std::isfinite(value); }
	else if constexpr (std::is_same_v<Value, Vector2>) { return std::isfinite(value.x) && std::isfinite(value.y); }
	else if constexpr (std::is_same_v<Value, Vector3>) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); }
	else if constexpr (std::is_same_v<Value, EulerAngles>) { return std::isfinite(value.pitch) && std::isfinite(value.yaw) && std::isfinite(value.roll); }
	else if constexpr (std::is_same_v<Value, Quaternion>) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && std::isfinite(value.w); }
	else if constexpr (std::is_same_v<Value, Transform>)
	{
		return IsFiniteFieldValue(value.position) && IsFiniteFieldValue(value.scale)
			&& std::isfinite(value.rotation.x) && std::isfinite(value.rotation.y) && std::isfinite(value.rotation.z) && std::isfinite(value.rotation.w);
	}
	else if constexpr (std::is_same_v<Value, Margin>) { return std::isfinite(value.left) && std::isfinite(value.top) && std::isfinite(value.right) && std::isfinite(value.bottom); }
	else { return true; }
}

// Inspector에서 속성을 어떻게 보여 줄지 정한다. 저장과 복제 여부와는 별개다.
enum class FieldVisibility : unsigned char
{
	// 보이고 편집할 수 있다.
	Editable,
	// 보이지만 편집 칸이 잠긴다.
	ReadOnly,
	// Inspector에 보이지 않는다.
	Hidden
};

/** 속성을 보일 조건이다. 같은 타입이나 부모의 int 또는 bool 속성 field의 값이 values 중 하나일 때만 보인다. bool은 false가 0, true가 1이다. */
struct FieldCondition
{
	std::string field;
	std::vector<int> values;
};

/** Inspector가 속성을 그릴 때 쓰는 표시 정보다. 값이 올바른지는 setter가 판단하며, 이 정보는 화면에만 쓴다. */
struct FieldDisplay
{
	// 비어 있으면 속성 이름을 자동 변환해 쓴다.
	std::string displayName;
	FieldVisibility visibility = FieldVisibility::Editable;
	// 드래그 칸에서 마우스 1픽셀당 바뀌는 양이다.
	float dragSpeed = 0.1f;
	// minValue < maxValue일 때만 드래그 범위로 쓴다. 기본값(둘 다 0)은 범위 없음이다.
	float minValue = 0.0f;
	float maxValue = 0.0f;
	// Vector3를 RGB 색 선택기로 그린다. 1을 넘는 값(HDR)도 그대로 둔다.
	bool isColor = false;
	// int 속성을 드롭다운으로 그릴 때의 이름 목록이다. 값 0, 1, 2...가 차례로 각 이름에 대응한다. 비어 있으면 숫자 칸으로 그린다.
	std::vector<std::string> enumNames;
	// 목록 속성에서 Inspector가 원소 추가와 삭제 버튼을 그릴지 정한다. 원소 값 편집은 이 값과 상관없이 된다.
	// 원소 개수가 다른 상태와 맞아야 하는 목록(예: 애니메이션 노드)은 false로 둔다.
	bool canResize = false;
	// 같은 값을 가진 속성끼리 접을 수 있는 제목 아래에 모은다. 비어 있으면 묶음 없이 맨 위에 그린다.
	std::string category;
	// 있으면 조건을 만족할 때만 Inspector에 보인다. 숨겨도 저장과 복제에는 들어간다.
	std::optional<FieldCondition> visibleWhen;
};

/** Inspector가 등록된 타입을 다룰 때 쓰는 표시 정보다. 저장, 생성 및 상속 규칙과는 별개다. */
struct TypeDisplay
{
	// true면 다른 시스템이 붙이고 떼는 내부용 타입이다. Inspector의 Add Component 메뉴에 보이지 않고 Remove Component도 막는다.
	bool isInternal = false;
	// Add Component 목록에서 마우스를 올렸을 때 보여 줄 설명이다. 비어 있으면 툴팁을 띄우지 않는다.
	std::string description;
};
