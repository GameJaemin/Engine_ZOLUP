#include "FieldValue.h"

namespace
{
	// 속성 값 비교에 쓰는 종류별 비교다. 수는 == 로 정확히 비교한다.
	bool AreEqual(const Vector2& a, const Vector2& b)
	{
		return a.x == b.x && a.y == b.y;
	}

	bool AreEqual(const Vector3& a, const Vector3& b)
	{
		return a.x == b.x && a.y == b.y && a.z == b.z;
	}

	bool AreEqual(const EulerAngles& a, const EulerAngles& b)
	{
		return a.pitch == b.pitch && a.yaw == b.yaw && a.roll == b.roll;
	}

	bool AreEqual(const Quaternion& a, const Quaternion& b)
	{
		return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
	}

	bool AreEqual(const Transform& a, const Transform& b)
	{
		return AreEqual(a.position, b.position) && AreEqual(a.rotation, b.rotation) && AreEqual(a.scale, b.scale);
	}

	bool AreEqual(const Margin& a, const Margin& b)
	{
		return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
	}

	// 에셋은 같은 객체를 공유하므로(복사 금지 계약) 포인터가 같으면 같은 에셋이다.
	bool AreEqual(const AssetReference& a, const AssetReference& b)
	{
		return a.GetType() == b.GetType() && a.GetAsset() == b.GetAsset();
	}

	bool AreEqual(const ComponentReference& a, const ComponentReference& b)
	{
		return a.objectID == b.objectID && a.componentType == b.componentType;
	}

	// bool, int, float, std::string은 == 가 있다.
	template <typename T>
	bool AreEqual(const T& a, const T& b)
	{
		return a == b;
	}

	// 아래 AreVariantsEqual이 목록 원소를 비교하려고 부르므로 먼저 선언한다.
	bool AreEqual(const FieldList& a, const FieldList& b);

	/** 두 variant가 같은 종류를 담았으면 그 종류의 AreEqual로 비교한다. 속성 값과 목록 원소에 함께 쓴다. */
	template <typename Variant>
	bool AreVariantsEqual(const Variant& a, const Variant& b)
	{
		if (a.index() != b.index()) { return false; }

		return std::visit([&b](const auto& left)
		{
			return AreEqual(left, std::get<std::decay_t<decltype(left)>>(b));
		}, a);
	}

	bool AreEqual(const FieldList& a, const FieldList& b)
	{
		if (a.elements.size() != b.elements.size()) { return false; }

		for (std::size_t index = 0; index < a.elements.size(); ++index)
		{
			if (!AreVariantsEqual(a.elements[index], b.elements[index])) { return false; }
		}
		return true;
	}
}

bool AreFieldValuesEqual(const FieldValue& a, const FieldValue& b)
{
	return AreVariantsEqual(a, b);
}
