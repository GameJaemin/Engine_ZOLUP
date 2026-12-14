#pragma once

#include <memory>

/**
 * 객체를 소유하지 않고 가리킨다. 가리키던 대상이 파괴되면(객체 삭제, 컴포넌트 제거, World 소멸) Get이 nullptr를 반환한다.
 * 멤버로 오래 들고 있을 참조에 쓴다. T는 GetAliveFlag를 friend로 열어 준 타입(Component와 그 파생)이다.
 */
template <typename T>
class WeakObjectPtr
{
public:
	WeakObjectPtr() = default;

	WeakObjectPtr(T* newReferenced)
		: referenced(newReferenced)
	{
		// 가리키지 않으면 aliveFlag는 비어 있고, 빈 aliveFlag는 만료로 보므로 Get이 nullptr를 반환한다.
		if (newReferenced != nullptr) { aliveFlag = newReferenced->GetAliveFlag(); }
	}

	/** 가리키는 대상이 살아 있으면 그 주소를, 파괴됐거나 가리키지 않으면 nullptr를 반환한다. */
	T* Get() const { return aliveFlag.expired() ? nullptr : referenced; }

private:
	// aliveFlag가 만료되지 않았을 때만 유효한 주소다.
	T* referenced = nullptr;
	std::weak_ptr<const void> aliveFlag;
};
