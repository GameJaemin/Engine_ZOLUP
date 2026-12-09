#pragma once

class PanelSlot;
class Widget;
template <typename Base> class TypeRegistry;

/** 엔진 위젯과 슬롯 타입을 모두 등록한다. Engine::Initialize가 한 번 호출하며, 하나라도 실패하면 false를 반환한다. */
bool RegisterEngineWidgetTypes(TypeRegistry<Widget>& widgets, TypeRegistry<PanelSlot>& slots);
