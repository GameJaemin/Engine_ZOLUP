#include "ComponentTypeIndex.h"

#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"

#include <cassert>
#include <cstddef>
#include <utility>

void ComponentTypeIndex::Add(Component& component)
{
	const std::vector<std::type_index>& keys = GetKeys(std::type_index(typeid(component)));

	// 중간에 할당이 실패하면 이미 넣은 목록에서 다시 빼서 바꾸지 않은 상태로 돌린다.
	std::size_t added = 0;
	try
	{
		for (; added < keys.size(); ++added)
		{
			ComponentList& list = lists[keys[added]];
			assert(!list.slots.contains(&component) && "같은 컴포넌트를 두 번 넣었다.");
			list.slots.emplace(&component, list.items.size());
			try
			{
				list.items.push_back(&component);
			}
			catch (...)
			{
				list.slots.erase(&component);
				throw;
			}
		}
	}
	catch (...)
	{
		for (std::size_t i = 0; i < added; ++i) { RemoveFromList(lists.at(keys[i]), component); }
		throw;
	}
}

void ComponentTypeIndex::Remove(const Component& component)
{
	const auto found = keysByType.find(std::type_index(typeid(component)));
	if (found == keysByType.end()) { return; }

	for (const std::type_index& key : found->second)
	{
		const auto list = lists.find(key);
		if (list != lists.end()) { RemoveFromList(list->second, component); }
	}
}

std::span<Component* const> ComponentTypeIndex::Find(std::type_index type) const
{
	const auto found = lists.find(type);
	if (found == lists.end()) { return {}; }
	return found->second.items;
}

void ComponentTypeIndex::Clear() noexcept
{
	lists.clear();
}

const std::vector<std::type_index>& ComponentTypeIndex::GetKeys(std::type_index exactType)
{
	if (const auto found = keysByType.find(exactType); found != keysByType.end()) { return found->second; }

	std::vector<std::type_index> keys{ exactType };
	if (const TypeInfo<Component>* type = TypeRegistry<Component>::Get().FindByType(exactType))
	{
		for (const TypeInfo<Component>* parent = type->parent; parent != nullptr; parent = parent->parent)
		{
			keys.push_back(parent->type);
		}
	}
	return keysByType.emplace(exactType, std::move(keys)).first->second;
}

void ComponentTypeIndex::RemoveFromList(ComponentList& list, const Component& component)
{
	const auto slot = list.slots.find(&component);
	if (slot == list.slots.end()) { return; }

	const std::size_t index = slot->second;
	list.slots.erase(slot);

	Component* last = list.items.back();
	list.items.pop_back();
	if (last != &component)
	{
		list.items[index] = last;
		// last는 이미 표에 있으므로 새로 할당하지 않는다.
		list.slots.find(last)->second = index;
	}
}
