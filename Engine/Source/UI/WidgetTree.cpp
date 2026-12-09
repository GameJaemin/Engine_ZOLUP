#include "UI/WidgetTree.h"

#include "Core/Log.h"
#include "Reflection/TypeRegistry.h"
#include "UI/PanelSlot.h"
#include "UI/PanelWidget.h"

#include <format>

namespace
{
	/** fields를 object에 쓴다. 모르는 필드나 setter가 거부한 값은 경고를 남기고 기본값으로 둔다. */
	template <typename Base>
	void ApplyFields(const TypeInfo<Base>& type, const std::vector<std::pair<std::string, FieldValue>>& fields, Base& object, std::string_view context)
	{
		for (const auto& [fieldName, value] : fields)
		{
			const FieldInfo<Base>* field = TypeRegistry<Base>::FindField(type, fieldName);
			if (field == nullptr || !field->set(object, value))
			{
				Log::Write(LogLevel::Warning, "WidgetTree", std::format("{}.{}.{}: value was not applied", context, type.name, fieldName));
			}
		}
	}

	/** node와 그 자손으로 위젯을 만든다. 구조가 틀리면 로그를 남기고 nullptr을 반환한다. context는 실패 로그의 앞부분이다. */
	std::unique_ptr<Widget> CreateWidget(const WidgetNodeData& node, const std::string& context)
	{
		const TypeInfo<Widget>* type = TypeRegistry<Widget>::Get().FindByName(node.typeName);
		if (type == nullptr || !type->create)
		{
			Log::Write(LogLevel::Error, "WidgetTree", std::format("{}: widget type {} cannot be created", context, node.typeName));
			return nullptr;
		}

		std::unique_ptr<Widget> widget = type->create();
		widget->SetName(node.name);
		ApplyFields(*type, node.fields, *widget, context);
		if (node.children.empty()) { return widget; }

		PanelWidget* panel = dynamic_cast<PanelWidget*>(widget.get());
		if (panel == nullptr)
		{
			Log::Write(LogLevel::Error, "WidgetTree", std::format("{}: {} has children but is not a panel", context, node.typeName));
			return nullptr;
		}

		const TypeRegistry<PanelSlot>& slotTypes = TypeRegistry<PanelSlot>::Get();
		for (std::size_t index = 0; index < node.children.size(); ++index)
		{
			const WidgetNodeData& childNode = node.children[index];
			const std::string childContext = std::format("{}.children[{}]", context, index);
			std::unique_ptr<Widget> child = CreateWidget(childNode, childContext);
			if (child == nullptr) { return nullptr; }

			PanelSlot* slot = panel->AddChild(std::move(child));
			if (slot == nullptr)
			{
				Log::Write(LogLevel::Error, "WidgetTree", std::format("{}: {} cannot take more children", childContext, node.typeName));
				return nullptr;
			}

			// 슬롯 종류는 패널이 정한다. 파일에 적힌 종류와 다르면 슬롯 필드의 뜻이 달라 만들지 않는다.
			const TypeInfo<PanelSlot>* slotType = slotTypes.Find(*slot);
			if (slotType == nullptr || slotType->name != childNode.slotTypeName)
			{
				Log::Write(LogLevel::Error, "WidgetTree", std::format("{}: slot type {} does not match the panel", childContext, childNode.slotTypeName));
				return nullptr;
			}
			ApplyFields(*slotType, childNode.slotFields, *slot, childContext);
		}
		return widget;
	}
}

WidgetTree::WidgetTree(std::string newName, std::string newPath, WidgetNodeData newRoot)
	: Asset(std::move(newName), std::move(newPath))
	, root(std::move(newRoot))
{
}

std::unique_ptr<Widget> InstantiateWidgetTree(const WidgetNodeData& root, std::string_view context)
{
	return CreateWidget(root, std::format("{}: root", context));
}

std::unique_ptr<Widget> InstantiateWidgetTree(const WidgetTree& tree)
{
	return InstantiateWidgetTree(tree.GetRoot(), tree.GetPath());
}

void LogWidgetNotFound(std::string_view name, const std::type_info& type)
{
	Log::Write(LogLevel::Warning, "WidgetTree", std::format("No widget named '{}' of type {}", name, type.name()));
}
