#pragma once
#include "IApplication.h"

#include <string>

class Engine;

// RenderMap → L_1F_Exhibition 이전 도구.
//
// --rendermap-dump=<level>  : 레벨을 엔진으로 펼쳐 로드한 뒤 모든 객체의 월드 위치와
//                             메시 경계 상자(cm)를 Saved/RenderMapDump.tsv에 쓴다.
//                             RenderMap 배치에 기능을 맞추는 좌표 근거로 쓴다. 맵은 쓰지 않는다.
struct RenderMap1F final : IApplication {
  enum class Mode { Dump };
  RenderMap1F(Mode mode, std::string level) : mode(mode), level(std::move(level)) {}
  bool UsesGui() const noexcept override { return true; } // content components touch ImGui on register
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override {}
  void OnShutdown() noexcept override;

private:
  bool Dump(Engine &e);
  Mode mode;
  std::string level;
};
