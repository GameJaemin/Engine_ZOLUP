#pragma once

#include "Asset.h"
#include "Reflection/FieldValue.h"
#include "UI/Widget.h"

#include <memory>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

/** UI 파일 안 위젯 하나의 저장 데이터다. 위젯 객체가 아니라 InstantiateWidgetTree가 위젯을 만들 재료다. */
struct WidgetNodeData
{
	// TypeRegistry<Widget>의 타입 이름이다.
	std::string typeName;
	// FindWidget이 찾는 이름이다. 비어 있을 수 있고, 비어 있지 않으면 한 파일 안에서 유일해야 한다.
	std::string name;
	// 위젯 필드의 이름과 값이다. 없는 필드는 위젯의 기본값을 쓴다.
	std::vector<std::pair<std::string, FieldValue>> fields;
	// 부모 패널 안 슬롯의 TypeRegistry<PanelSlot> 타입 이름과 필드다. 루트는 둘 다 비어 있다.
	std::string slotTypeName;
	std::vector<std::pair<std::string, FieldValue>> slotFields;
	// 추가 순서다. 뒤의 자식이 위에 그려진다.
	std::vector<WidgetNodeData> children;
};

/**
 * UI 파일(.widget.json) 하나의 내용이다. 이름과 경로는 정체성이고, 값은 root에 있다. 위젯은 InstantiateWidgetTree로 만든다.
 * 쓰는 쪽은 const로 공유한다. 파일로 만든 트리의 값은 AssetManager::ReloadWidgetTreeFile이 메인 스레드에서 프레임 사이에 같은 객체 안에서 바꿀 수 있다.
 */
class WidgetTree : public Asset
{
public:
	WidgetTree(std::string newName, std::string newPath, WidgetNodeData newRoot);

	// 루트 위젯의 데이터다.
	WidgetNodeData root;
};

/**
 * root 데이터로 새 위젯 한 벌을 만든다. context는 로그 앞에 붙이는 위치 설명이다. 실패 규칙과 소유는 아래 에셋 버전과 같다.
 * 에디터처럼 에셋이 아닌 데이터 사본을 가진 쪽이 쓴다.
 */
std::unique_ptr<Widget> InstantiateWidgetTree(const WidgetNodeData& root, std::string_view context);

/**
 * tree의 데이터로 새 위젯 한 벌을 만든다. 부를 때마다 새로 만들며, 돌려받은 쪽이 소유한다.
 * 타입을 만들 수 없거나, 패널이 아닌데 자식이 있거나, 패널이 자식을 더 받지 않거나, 슬롯 타입이 파일과 다르면 로그를 남기고 nullptr을 반환한다.
 * setter가 거부한 필드는 경고를 남기고 기본값으로 둔다.
 * 위젯 콜백이 게임 객체를 가리키면, 띄운 쪽이 그 객체가 끝날 때(EndPlay) 위젯 층에서 직접 뗀다.
 */
std::unique_ptr<Widget> InstantiateWidgetTree(const WidgetTree& tree);

/** FindWidget이 찾지 못했을 때 경고를 남긴다. FindWidget만 부른다. */
void LogWidgetNotFound(std::string_view name, const std::type_info& type);

/** root와 그 자손을 깊이 우선으로 돌며 이름이 name이고 T이거나 T의 파생인 첫 위젯을 찾는다. 찾지 못하면 nullptr이다. 로그는 남기지 않는다. */
template <typename T>
const T* FindWidgetInTree(const Widget& root, std::string_view name)
{
	if (root.GetName() == name)
	{
		if (const T* typed = dynamic_cast<const T*>(&root)) { return typed; }
	}
	for (std::size_t index = 0; index < root.GetChildCount(); ++index)
	{
		if (const T* found = FindWidgetInTree<T>(root.GetChildAt(index), name)) { return found; }
	}
	return nullptr;
}

/** root와 그 자손에서 이름이 name이고 T인 첫 위젯을 찾는다. 없거나 타입이 다르면 이름과 타입을 담은 경고를 남기고 nullptr을 반환한다. */
template <typename T>
const T* FindWidget(const Widget& root, std::string_view name)
{
	const T* found = FindWidgetInTree<T>(root, name);
	if (found == nullptr) { LogWidgetNotFound(name, typeid(T)); }
	return found;
}

template <typename T>
T* FindWidget(Widget& root, std::string_view name)
{
	// root를 고칠 수 있으면 그 자손도 고칠 수 있다.
	return const_cast<T*>(FindWidget<T>(static_cast<const Widget&>(root), name));
}
