#pragma once

#include "Renderer/ParticleEffect.h"

#include <memory>
#include <string>

/**
 * Content Browser에서 연 파티클 효과 파일(.particle.json) 하나의 값을 고치는 창이다.
 * 바꾸면 파일에 바로 쓰고 같은 효과 객체에 다시 읽으므로 Undo가 없다. 이 효과를 쓰는 모든 방출기에 적용된다.
 */
class ParticleEditorPanel
{
public:
	/** 저장소 루트 기준 relativePath의 효과 파일을 열고 창을 앞으로 가져온다. 이미 연 파일이 있으면 바꾼다. 읽지 못하면 로그를 남기고 지금 연 파일을 유지한다. */
	void Open(const std::string& relativePath);

	/** 연 파일이 없으면 아무것도 그리지 않는다. 창의 닫기 버튼을 누르면 파일을 닫는다. */
	void Draw();

	/** 에셋 캐시가 새 객체로 바뀐 뒤 부른다. 연 파일이 있으면 같은 경로로 다시 찾아 쥔다. 찾지 못하면 로그를 남기고 창을 닫는다. */
	void ReopenAfterAssetReload();

private:
	// 연 효과다. 파일을 고치면 ReloadParticleEffectFile이 이 객체의 값을 바꾼다. nullptr면 창이 닫힌 상태다.
	std::shared_ptr<const ParticleEffect> effect;
	bool shouldFocusWindow = false;
};
