#include "Input/InputDispatcher.h"

#include "Component/InputComponent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Input/KeyBinding.h"

#include <algorithm>
#include <cstddef>

namespace
{
	KeyTrigger ToKeyTrigger(KeyEventType keyEventType)
	{
		if (keyEventType == KeyEventType::Pressed) { return KeyTrigger::Pressed; }

		return KeyTrigger::Released;
	}
}

void InputDispatcher::AddInputComponent(InputComponent* inputComponent)
{
	if (inputComponent == nullptr) { return; }

	const bool isAdded = std::find(inputComponents.begin(), inputComponents.end(), inputComponent) != inputComponents.end();
	if (isAdded) { return; }

	inputComponents.push_back(inputComponent);
}

void InputDispatcher::RemoveInputComponent(InputComponent* inputComponent)
{
	auto found = std::find(inputComponents.begin(), inputComponents.end(), inputComponent);
	if (found == inputComponents.end()) { return; }

	// 도는 중이면 번호가 밀리지 않게 자리만 비운다.
	if (isDispatching)
	{
		*found = nullptr;
		return;
	}

	// 남은 컴포넌트의 추가 순서를 유지하려고 erase를 쓴다.
	inputComponents.erase(found);
}

void InputDispatcher::Dispatch(const InputState& inputState, float deltaTime)
{
	// 지난 전달에서 비운 자리를 지운다. 콜백 예외로 지난 전달이 중단됐어도 여기서 정리된다.
	std::erase(inputComponents, nullptr);
	isDispatching = true;
	// 전달 중에 추가된 컴포넌트는 다음 프레임부터 받는다.
	const std::size_t count = inputComponents.size();

	// ----------
	// 키 누름 및 뗌 이벤트 전달
	// ----------
	// 이벤트를 바깥 반복에 두어, 키가 달라도 앞선 이벤트를 모든 컴포넌트가 처리한 뒤 다음 이벤트로 넘어간다.
	for (const KeyEvent& keyEvent : inputState.GetFrameEvents())
	{
		const KeyTrigger trigger = ToKeyTrigger(keyEvent.type);
		for (std::size_t slot = 0; slot < count; ++slot)
		{
			ExecuteBindings(slot, keyEvent.key, trigger, deltaTime);
		}
	}

	// ----------
	// 현재 눌린 키의 Held 바인딩 실행
	// ----------
	// Held는 이벤트가 아니라 전달 시점의 눌림 상태로 정하므로, 한 프레임 안에 눌렀다 뗀 키는 실행하지 않는다.
	for (std::size_t index = 0; index < KeyCount; ++index)
	{
		const Key key = static_cast<Key>(index);
		if (!inputState.IsKeyDown(key)) { continue; }

		for (std::size_t slot = 0; slot < count; ++slot)
		{
			ExecuteBindings(slot, key, KeyTrigger::Held, deltaTime);
		}
	}

	isDispatching = false;
}

void InputDispatcher::ExecuteBindings(std::size_t slot, Key key, KeyTrigger trigger, float deltaTime)
{
	const InputComponent* inputComponent = inputComponents[slot];
	// 꺼진 객체의 컴포넌트는 입력을 받지 않는다.
	if (inputComponent == nullptr || !inputComponent->IsOwnerActive()) { return; }

	// 콜백에서 추가한 바인딩은 이번 키 처리에 넣지 않는다.
	const std::size_t bindingCount = inputComponent->GetBindings().size();
	for (std::size_t index = 0; index < bindingCount; ++index)
	{
		// 앞 콜백이 이 컴포넌트를 떼었으면 파괴됐으므로 더 읽지 않는다.
		inputComponent = inputComponents[slot];
		if (inputComponent == nullptr) { return; }

		const KeyBinding& binding = inputComponent->GetBindings()[index];
		if (binding.key != key || binding.trigger != trigger) { continue; }

		// 콜백의 BindKey로 목록이 커지면 원본이 옮겨지므로 복사본을 부른다.
		const KeyAction action = binding.action;
		action(deltaTime);
	}
}
