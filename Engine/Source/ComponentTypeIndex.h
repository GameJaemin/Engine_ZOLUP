#pragma once

#include <span>
#include <typeindex>
#include <unordered_map>
#include <vector>

class Component;

/**
 * 타입마다 그 타입이거나 파생 타입인 컴포넌트의 목록이다. 컴포넌트는 빌리기만 한다.
 * World가 하나씩 소유하고, GameObject가 컴포넌트를 붙이고 떼거나 파괴될 때 갱신한다. 메인 스레드에서 사용한다.
 * 파생 관계는 TypeRegistry<Component>의 부모 사슬로 정하므로, 등록하지 않은 타입은 자기 타입으로만 찾을 수 있다.
 */
class ComponentTypeIndex
{
public:
	/**
	 * component를 실제 타입과 등록부의 부모 타입마다 목록에 넣는다. 이미 들어 있으면 안 된다.
	 * 처음 보는 실제 타입이면 등록부에서 부모 사슬을 읽어 캐시하므로, 타입 등록이 끝난 뒤에 부른다.
	 * 할당 실패 시 목록을 바꾸지 않고 예외를 전파한다.
	 */
	void Add(Component& component);

	/** Add로 넣은 component를 모든 목록에서 뺀다. 각 목록의 마지막 원소가 빈 자리로 옮겨지므로 순서가 바뀐다. 없으면 아무것도 하지 않는다. */
	void Remove(const Component& component);

	/**
	 * type이거나 그 파생 타입인 컴포넌트를 빌려준다. 순서는 정해져 있지 않다.
	 * 결과는 Add나 Remove가 불리면 무효화되므로, 순회 중에는 컴포넌트를 붙이거나 떼지 않는다.
	 */
	std::span<Component* const> Find(std::type_index type) const;

	/** 모든 목록을 비운다. 타입 캐시는 유지한다. */
	void Clear() noexcept;

private:
	struct ComponentList
	{
		std::vector<Component*> items;
		// items 안의 위치다. 빼낼 때 목록을 처음부터 찾지 않으려고 둔다.
		std::unordered_map<const Component*, std::size_t> slots;
	};

	/** exactType 자신부터 가장 위 부모까지의 타입이다. 처음이면 등록부에서 읽어 캐시한다. */
	const std::vector<std::type_index>& GetKeys(std::type_index exactType);

	/** list에서 component를 뺀다. 마지막 원소를 빈 자리로 옮기고 그 위치를 고친다. */
	static void RemoveFromList(ComponentList& list, const Component& component);

	std::unordered_map<std::type_index, ComponentList> lists;
	// 실제 타입마다 넣을 목록의 키다. 타입 등록은 실행 중에 바뀌지 않으므로 처음 계산한 값을 계속 쓴다.
	std::unordered_map<std::type_index, std::vector<std::type_index>> keysByType;
};
