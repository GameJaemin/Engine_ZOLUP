#include "NavGuidePointComponent.h"

#include "GameObject.h"

#include <cmath>

std::string NavGuidePointComponent::ReachedFlag() const {
  const GameObject *object = GetGameObject();
  return "nav:" + (key.empty() && object ? object->GetName() : key);
}

bool NavGuidePointComponent::Register(TypeRegistry<Component> &r) {
  using C = NavGuidePointComponent;
  bool ok = r.Register<C, Component>(
      "NavGuidePointComponent",
      {.description = "길 안내 지점 · 개발자 도구 \"길 안내 표시\"를 켜면 조건이 맞는 지점 중 order가 가장 작은 곳에 "
                      "목표 마커와 남은 거리(m)를 띄운다. 도착 반경에 들어오면 다음 지점으로 넘어간다"});
  const auto text = [&](const char *name, std::string C::*field, const char *label) {
    return r.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field](C &c, std::string v) {
          c.*field = std::move(v);
          return true;
        },
        {.displayName = label});
  };
  const auto number = [&](const char *name, float C::*field, const char *label, float lo, float hi) {
    return r.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field, lo, hi](C &c, float v) {
          if (!std::isfinite(v) || v < lo || v > hi)
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label, .dragSpeed = 1, .minValue = lo, .maxValue = hi});
  };
  ok = r.AddField<C>(
           "order", [](const C &c) { return c.order; },
           [](C &c, int v) {
             if (v < 0 || v > 100000)
               return false;
             c.order = v;
             return true;
           },
           {.displayName = "순서 (작을수록 먼저)"}) && ok;
  ok = text("showWhen", &C::showWhen, "보이기 시작 조건 (비우면 처음부터 · |는 또는 · 예: chapter:1,fired:TRG01_02)") && ok;
  ok = text("doneWhen", &C::doneWhen, "끝 조건 (비우면 도착으로만 끝남 · |는 또는 · 예: card1|stairs.unlocked)") && ok;
  ok = number("arriveRadius", &C::arriveRadius, "도착 반경 cm (0이면 도착으로 끝나지 않음)", 0, 2000) && ok;
  ok = number("markerHeight", &C::markerHeight, "마커 높이 cm", -500, 1000) && ok;
  ok = text("key", &C::key, "도착 기록 이름 (비우면 오브젝트 이름)") && ok;
  ok = text("itemID", &C::itemID, "따라갈 아이템 designID (집은 동안은 끝난 것으로 봄)") && ok;
  return ok;
}
