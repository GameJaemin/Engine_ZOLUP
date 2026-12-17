#pragma once

#include "AssetReference.h"
#include "Texture/Texture2D.h"

#include <optional>
#include <string>
#include <string_view>
#include <typeindex>

class AssetManager;

/** 파일에 적을 수 있는 에셋 참조다. path가 비어 있으면 "지정 안 함"이다. */
struct SavedAssetReference
{
	// 에셋 타입 이름이다. "StaticMesh", "Material", "Texture"(Texture2D), "TextureCube", "Model", "AudioClip", "ParticleEffect", "Font", "WidgetTree", "Sprite" 중 하나다.
	std::string type;
	// 에셋 경로(Asset::GetPath)의 파일 부분을 디스크의 실제 표기로 바꾼 값이다. 파일이 없으면(Missing이거나 지워짐) 보관한 경로 그대로다. 비어 있으면 가리키지 않는 참조다.
	std::string path;
	// Texture2D만 쓴다. 같은 파일도 색 공간이 다르면 다른 Texture2D라서 경로와 함께 정체성이 된다. 다른 타입은 nullopt다.
	// 저장 형식(RGBA8, BC7)은 캐시에 따라 달라지므로 적지 않는다.
	// TextureCube는 형식과 면 크기가 파일 내용으로 정해져 경로만으로 정체성이 정해진다.
	std::optional<TextureColorSpace> textureColorSpace;
};

/** 에셋 타입의 저장 이름(SavedAssetReference::type에 쓰는 값)을 반환한다. 저장할 수 없는 타입이면 빈 문자열이다. */
std::string_view GetSavedAssetTypeName(std::type_index type);

/**
 * 저장할 수 있는 참조로 바꾼다. 가리키지 않는 참조는 빈 경로로 성공한다.
 * 저장한 정보로 assets에서 다시 얻은 에셋이 원래와 같은 객체일 때만 성공하므로, 성공한 결과는 LoadAssetReference로 같은 객체를 돌려준다.
 * Missing 에셋은 디스크 확인과 다시 얻기 확인 없이 보관한 경로(Texture2D는 색 공간까지)를 그대로 적는다.
 * 읽은 뒤에 파일이 지워진 에셋은 경고를 남기고 보관한 경로를 그대로 적는다.
 * 지원하지 않는 타입이거나, 경로가 없거나, 경로로 같은 에셋을 다시 얻을 수 없으면 context와 이유를 로그로 남기고 nullopt를 반환한다.
 */
[[nodiscard]] std::optional<SavedAssetReference> SaveAssetReference(const AssetReference& reference, AssetManager& assets, std::string_view context);

/**
 * 저장한 참조로 에셋을 다시 얻는다. 같은 경로면 AssetManager가 캐시한 같은 객체다. 빈 경로는 가리키지 않는 참조로 성공한다.
 * 에셋을 읽지 못하면 경로만 보관한 Missing 객체(AssetManager::GetMissingAsset)로 성공한다.
 * 타입 이름이 틀리거나, Texture2D의 색 공간이 없거나, 경로를 정리하지 못해 Missing 객체도 만들 수 없으면 context와 이유를 로그로 남기고 nullopt를 반환한다.
 */
[[nodiscard]] std::optional<AssetReference> LoadAssetReference(const SavedAssetReference& saved, AssetManager& assets, std::string_view context);
