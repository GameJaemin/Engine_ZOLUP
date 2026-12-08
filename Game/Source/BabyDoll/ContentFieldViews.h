#pragma once

#include "Component/ComponentTypeRegistry.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

class PrototypePlacementComponent;

// Normalize callbacks once before expanding a field's content views.
// Each view still uses the registry's normal value/reference validation.
namespace ContentFieldViews
{
namespace Detail
{
template <class Value>
using Getter = std::function<Value(const PrototypePlacementComponent&)>;
template <class Value>
using Setter = std::function<bool(PrototypePlacementComponent&, const Value&)>;

// Implemented once per supported value type in ContentFieldViews.cpp.
template <class Value>
bool ExposeValue(ComponentTypeRegistry& registry, std::string_view field,
                 Getter<Value> get, Setter<Value> set,
                 ComponentFieldDisplay display, bool transient);
}

template <class G, class S>
bool Expose(ComponentTypeRegistry& registry, std::string_view field, G get, S set,
            ComponentFieldDisplay display = {}, bool transient = false)
{
	using C = PrototypePlacementComponent;
	using Value = std::remove_cvref_t<std::invoke_result_t<G&, const C&>>;
	using Result = std::invoke_result_t<S&, C&, const Value&>;
	static_assert(std::is_same_v<Result, void> || std::is_same_v<Result, bool>,
	              "Content field setters must return void or bool.");
	static_assert(std::is_same_v<Value, bool> || std::is_same_v<Value, int> ||
	              std::is_same_v<Value, float> || std::is_same_v<Value, std::string> ||
	              std::is_same_v<Value, Vector3> || std::is_same_v<Value, Transform> ||
	              std::is_same_v<Value, const C*>,
	              "Add an explicit ExposeValue instantiation for a new content field type.");

	Detail::Getter<Value> getter = std::move(get);
	Detail::Setter<Value> setter = [set = std::move(set)](C& component, const Value& value) mutable
	{
		if constexpr (std::is_void_v<Result>)
		{
			std::invoke(set, component, value);
			return true;
		}
		else { return std::invoke(set, component, value); }
	};
	return Detail::ExposeValue<Value>(registry, field, std::move(getter), std::move(setter),
	                                  std::move(display), transient);
}
}
