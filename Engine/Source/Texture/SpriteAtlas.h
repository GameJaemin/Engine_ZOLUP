#pragma once

#include "Asset.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class Sprite;
class Texture2D;

/** 아틀라스 파일(.spriteatlas.json) 하나에서 만든 텍스처와 스프라이트들이다. */
class SpriteAtlas : public Asset
{
public:
	/** 파일 이름에서 확장자를 뺀 UTF-8 이름과 저장소 루트 기준 UTF-8 상대 경로(구분자 /)를 받는다. 경로는 스프라이트 경로의 "|하위이름" 앞부분과 같다. */
	SpriteAtlas(std::string newName, std::string newPath);

public:
	std::shared_ptr<const Texture2D> texture;
	// 칸 번호 순서(왼쪽 위에서 오른쪽, 다음 줄)다. 각 경로는 "파일경로|#번호"(Paths::MakeSubAssetNames의 이름 없는 하위 이름)이며 번호는 0부터다.
	std::vector<std::shared_ptr<const Sprite>> sprites;
};

/** 아틀라스 파일에 적힌 값이다. */
struct SpriteAtlasSettings
{
	// 저장소 루트 기준 .png 경로다.
	std::string texturePath;
	// 텍스처를 나누는 열과 행 수다. 1 이상이며, 텍스처 너비와 높이가 각각 나누어떨어져야 한다(AssetManager가 불러올 때 본다).
	int columns = 1;
	int rows = 1;
};

/**
 * 절대 경로의 아틀라스 파일을 읽고 검사한다. texture, columns, rows는 모두 있어야 하며 모르는 항목과 반복은 실패다.
 * 실패하면 이유를 로그로 남기고 outSettings를 바꾸지 않은 채 false를 반환한다.
 */
bool ReadSpriteAtlasFile(const std::filesystem::path& absolutePath, SpriteAtlasSettings& outSettings);
