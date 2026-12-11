#pragma once

#include "Renderer/Material.h"

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

/**
 * Content Browser에서 연 재질 파일(.material.json) 하나의 Base, 셰이딩 모델, 텍스처 칸과 털 값을 고치는 창이다.
 * 고르면 파일에 바로 쓰고 같은 재질 객체에 다시 읽으므로 Undo가 없다. 털 값만 드래그가 끝날 때까지 창이 사본으로 들고 있다.
 */
class MaterialEditorPanel
{
public:
	/** 저장소 루트 기준 relativePath의 재질 파일을 열고 창을 앞으로 가져온다. 이미 연 파일이 있으면 바꾼다. 읽지 못하면 로그를 남기고 지금 연 파일을 유지한다. */
	void Open(const std::string& relativePath);

	/** 연 파일이 없으면 아무것도 그리지 않는다. 창의 닫기 버튼을 누르면 파일을 닫는다. */
	void Draw();

	/** 에셋 캐시가 새 객체로 바뀐 뒤 부른다. 연 파일이 있으면 같은 경로로 다시 찾아 쥐고 편집 중인 사본을 버린다. 찾지 못하면 로그를 남기고 창을 닫는다. */
	void ReopenAfterAssetReload();

private:
	/** Base 칸에 쓸 base 경로다. 파일을 처음 볼 때만 읽고, 읽지 못하면(이유는 읽는 함수가 남김) base가 없는 것으로 기억한다. */
	const std::optional<std::string>& GetCachedBasePath();

	// 연 재질이다. 파일을 고치면 ReloadMaterialFile이 이 객체의 값을 바꾼다. nullptr면 창이 닫힌 상태다.
	std::shared_ptr<const Material> material;
	// 매 프레임 파일을 읽지 않으려고 연 파일의 base 경로를 기억한다. 비어 있으면 아직 읽지 않았다.
	std::optional<std::optional<std::string>> basePathCache;
	bool shouldFocusWindow = false;
	// 편집 중인 털 값 사본이다. 드래그하는 동안 매 프레임 파일을 쓰지 않으려고, 편집 중이 아니면 매 프레임 재질 값으로 맞춘다.
	FurMaterialParameters editedFur;
	// editedFur를 고쳤고 아직 파일에 쓰지 않았다. 입력 칸이 모두 놓이면 쓴다.
	bool isFurEdited = false;
};
