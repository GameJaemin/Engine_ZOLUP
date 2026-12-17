#pragma once

#include "Animation/AnimationClip.h"
#include "Asset.h"
#include "Core/Math/Vector3.h"
#include "GLTF/GLTFSceneNode.h"
#include "Texture/TextureCache.h"

#include <compare>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class AudioClip;
class BakedEnvironment;
class Font;
class Material;
class ParticleEffect;
struct Prefab;
class Sequence;
struct Skin;
class Sprite;
class SpriteAtlas;
class StaticMesh;
class Texture2D;
class TextureCube;
enum class TextureColorSpace;
class WidgetTree;

/**
 * glTF 파일 하나에서 불러온 메시들과 배치표와 애니메이션 클립들과 스킨들이다. 모두 엔진 좌표계(왼손, cm)다.
 * 장면에 놓기 전의 원본이며, 배치는 배치표를 읽어 만든 GameObject가 맡는다.
 */
class Model : public Asset
{
public:
	/**
	 * 파일 이름에서 확장자를 뺀 UTF-8 이름과 저장소 루트 기준 UTF-8 상대 경로(구분자 /)를 받는다.
	 * 경로는 메시와 클립 경로의 "|하위이름" 앞부분과 같으며, AssetManager의 캐시 키(정규화한 절대 경로로 만든 키)와는 다르다.
	 */
	Model(std::string newName, std::string newPath);

public:
	// glTF meshes 번호 순서다. 각 경로는 "파일경로|하위이름"(Paths::MakeSubAssetNames)이며, 이 경로로 같은 메시를 다시 얻고 저장한다.
	// 각 메시의 materials는 슬롯마다 nullptr가 아니며 materials나 defaultMaterial의 객체를 함께 가리킨다. 같은 재질을 쓰는 슬롯끼리 같은 객체를 공유한다.
	std::vector<std::shared_ptr<const StaticMesh>> meshes;
	// glTF 파일의 재질 목록과 같은 순서다. 각 경로는 "파일경로|하위이름"이다. 어느 메시도 쓰지 않는 재질도 들어 있다.
	std::vector<std::shared_ptr<const Material>> materials;
	// 재질을 지정하지 않은 메시가 쓰는 glTF 기본 재질(흰색, 금속성 1, 거칠기 1)이다. 경로는 "파일경로|#default"다.
	// 그런 메시가 없으면 nullptr이다.
	std::shared_ptr<const Material> defaultMaterial;
	// glTF nodes 번호 순서다. 각 노드의 mesh 번호로 meshes를 찾는다.
	std::vector<GLTFSceneNode> sceneNodes;
	// glTF animations 번호 순서다. 각 경로는 "파일경로|하위이름"이다. 클립의 node 번호로 sceneNodes를 찾는다.
	std::vector<std::shared_ptr<const AnimationClip>> animations;
	// glTF skins 번호 순서다. sceneNodes의 skin 번호로 찾고, 각 스킨의 joints는 sceneNodes 번호다.
	std::vector<std::shared_ptr<const Skin>> skins;
};

/**
 * 불러온 CPU 자산을 경로별로 보관하고 재사용한다. Engine이 값으로 소유하며 Get으로 어디서든 빌려 쓴다.
 * 한 번에 하나만 존재해야 하고 메인 스레드에서 사용한다.
 */
class AssetManager
{
	// 생성과 소멸
public:
	/** 이 매니저를 Get의 대상으로 등록한다. 이미 등록된 매니저가 있으면 안 된다. */
	AssetManager();

	/** Get의 등록을 해제한다. */
	~AssetManager();

	AssetManager(const AssetManager&) = delete;
	AssetManager& operator=(const AssetManager&) = delete;
	AssetManager(AssetManager&&) = delete;
	AssetManager& operator=(AssetManager&&) = delete;

	// 전역 접근
public:
	/** 등록된 매니저를 빌려준다. 매니저가 살아 있는 동안(엔진 생성부터 소멸까지)만 호출한다. */
	static AssetManager& Get();

private:
	// 비소유. 생성자에서 등록하고 소멸자에서 비운다. 등록된 매니저가 없으면 nullptr이다.
	static AssetManager* instance;

	// 모델
public:
	/**
	 * 메인 스레드에서 저장소 루트 기준 UTF-8 경로의 glTF 파일에서 모든 메시, 재질, 배치표와 애니메이션 클립을 불러온다.
	 * 파일명과 폴더명의 대소문자는 실제 자산 경로에 맞춘다.
	 * 이 매니저의 수명 동안 보관하고, 같은 경로 요청에 재사용한다. 실패하면 nullptr를 반환한다.
	 */
	std::shared_ptr<const Model> LoadModel(std::string_view relativePath);

	/**
	 * "모델경로|하위이름" 경로의 메시를 돌려준다. 모델을 아직 불러오지 않았으면 불러온다.
	 * 모델을 불러오지 못하거나, 경로 형식이 틀리거나, 그 하위 이름의 메시가 없으면 로그를 남기고 nullptr를 반환한다.
	 */
	[[nodiscard]] std::shared_ptr<const StaticMesh> LoadStaticMesh(std::string_view path);

	/**
	 * "모델경로|하위이름" 경로의 애니메이션 클립을 돌려준다. 모델을 아직 불러오지 않았으면 불러온다.
	 * 모델을 불러오지 못하거나, 경로 형식이 틀리거나, 그 하위 이름의 클립이 없으면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const AnimationClip> LoadAnimationClip(std::string_view path);

	/**
	 * "모델경로|하위이름" 또는 "모델경로|#default"(기본 재질) 경로의 모델 재질을 돌려준다.
	 * 하위 이름이 없는 경로는 재질 파일(.material.json)로 읽는다(LoadMaterialFile 참고).
	 * 모델이나 텍스처를 아직 불러오지 않았으면 불러온다.
	 * 모델이나 텍스처를 불러오지 못하거나, 경로 형식이 틀리거나, 그 하위 이름의 재질이 없거나, 기본 재질을 쓰는 메시가 없으면 로그를 남기고 nullptr를 반환한다.
	 */
	[[nodiscard]] std::shared_ptr<const Material> LoadMaterial(std::string_view path);

	/**
	 * 재질 파일을 다시 읽어, 이미 불러온 재질이면 같은 객체의 값만 바꾸고 그 객체를 돌려준다. 쥔 곳은 다시 지정하지 않아도 된다.
	 * 메인 스레드에서 프레임 사이에 부른다. 아직 불러오지 않았으면 처음 불러온다.
	 * 다시 읽지 못하면 로그를 남기고 값을 바꾸지 않은 채 nullptr를 반환한다.
	 */
	std::shared_ptr<const Material> ReloadMaterialFile(std::string_view relativePath);

private:
	/**
	 * 재질 파일(.material.json)로 재질을 만든다. 같은 파일은 처음 만든 객체를 돌려준다.
	 * 이름이 .material.json으로 끝나지 않거나, 파일이 틀렸거나, base가 모델 재질이 아니거나, base나 텍스처를 불러오지 못하면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const Material> LoadMaterialFile(std::string_view relativePath);

	std::unordered_map<std::string, std::shared_ptr<const Model>> models;
	// 재질 파일의 캐시 키에서 그 파일로 만든 재질로 가는 캐시다. ReloadMaterialFile이 값을 바꾸므로 const가 아니다.
	std::unordered_map<std::string, std::shared_ptr<Material>> materialFiles;

	// 텍스처
public:
	/**
	 * 저장소 루트 기준 UTF-8 경로의 PNG를 colorSpace로 해석해 불러오며, 같은 경로와 색 공간은 캐시해 재사용한다.
	 * GPU 준비는 렌더링 단계에서 수행한다. 로딩 실패는 nullptr를 반환하며, 경로 변환과 할당 예외는 전파한다.
	 */
	std::shared_ptr<const Texture2D> LoadTexture2D(std::string_view relativePath, TextureColorSpace colorSpace);

	/**
	 * 재질 칸에 쓸 텍스처를 불러온다. 텍스처 캐시(BC7, 밉 포함)가 있으면 그것을, 없으면 LoadTexture2D의 PNG 텍스처를 돌려준다.
	 * 성공하면 텍스처 캐시 빌드 대상으로 기록한다. 픽셀을 CPU에서 읽을 곳은 형식이 바뀔 수 있으므로 LoadTexture2D를 쓴다.
	 */
	std::shared_ptr<const Texture2D> LoadMaterialTexture(std::string_view relativePath, TextureColorSpace colorSpace);

	/** 지금까지 재질이 불러온 텍스처의 캐시 파일을 만든다. 메인 스레드를 막으며, 텍스처마다의 결과는 로그로 남긴다. */
	TextureCacheBuildSummary BuildMaterialTextureCache();

	/**
	 * 저장소 루트 기준 UTF-8 경로의 Radiance HDR(.hdr) equirect 이미지를 큐브(RGBA16Float)로 바꿔 불러오며, 같은 경로는 캐시해 재사용한다.
	 * 면 크기는 GetEquirectCubeFaceSize를 따른다. 실패하면 로그를 남기고 nullptr를 반환하며, 경로 변환과 할당 예외는 전파한다.
	 */
	std::shared_ptr<const TextureCube> LoadTextureCube(std::string_view relativePath);

	/**
	 * source 큐브의 구운 반사 큐브와 확산 큐브를 원본 옆의 구운 파일(.ibl)에서 읽는다. 같은 경로의 원본이면 캐시한 같은 객체다.
	 * 굽지 않으며, 구운 파일이 지금 원본으로 구운 것인지도 확인하지 않는다. 굽기와 그 확인은 에디터가 한다.
	 * source의 경로가 비어 있거나 구운 파일이 없거나 읽지 못하면 로그를 남기고 nullptr를 반환한다. 실패한 원본은 다시 읽지 않고 로그도 다시 남기지 않는다.
	 * 할당 예외는 전파한다.
	 */
	std::shared_ptr<const BakedEnvironment> LoadBakedEnvironment(const TextureCube& source);

	/**
	 * 저장소 루트 기준 UTF-8 경로의 원본 큐브에 대해 기억한 구운 결과와 실패 기록을 지운다. 다음 LoadBakedEnvironment가 파일을 다시 읽는다.
	 * 구운 파일을 새로 쓴 뒤에 부른다. 이미 렌더러에 올라간 이전 텍스처는 해제하지 않는다.
	 */
	void UnloadBakedEnvironment(std::string_view sourceAssetPath);

private:
	/**
	 * 저장소 루트 기준 UTF-8 경로의 이미지를 합쳐 선형 ORM 텍스처를 만든다.
	 * 빈 경로는 해당 이미지가 없다는 뜻이며, 같은 입력 조합은 매니저 수명 동안 재사용한다.
	 * 두 경로가 모두 비었거나 로딩, 합성 또는 초기화에 실패하면 nullptr를 반환한다.
	 * 만든 텍스처는 파일에서 다시 만들 수 없어 빈 경로다. 경로 변환과 할당 예외는 전파한다.
	 */
	std::shared_ptr<const Texture2D> LoadORMTexture(std::string_view occlusionPath, std::string_view metallicRoughnessPath);

	/**
	 * 원본 이미지 또는 흰색 한 픽셀에 선형 RGB 발광 계수(0~1)를 적용한 sRGB 텍스처를 준비해 공유한다.
	 * 원본이 있고 계수가 모두 1이면 LoadMaterialTexture의 텍스처를 그대로 돌려준다. 새로 만든 텍스처는 파일에서 다시 만들 수 없어 빈 경로다.
	 */
	std::shared_ptr<const Texture2D> LoadEmissiveTexture(std::string_view texturePath, const Vector3& factor);

	/** source의 텍스처 캐시가 있으면 name, path의 텍스처로 읽는다. 없거나 읽지 못하면 nullptr이며, 그때는 부르는 쪽이 PNG를 쓴다. */
	std::shared_ptr<const Texture2D> LoadCachedTexture(const TextureCacheSource& source, std::string name, std::string path);

	/** PNG로 대신 읽은 텍스처를 알린다. 크기가 4의 배수가 아니면 압축 대상이 아니라 알리지 않는다. 경고는 매니저 수명 동안 한 번이다. */
	void NoteTextureCacheMiss(const TextureCacheSource& source, const Texture2D& fallback);

private:
	// 발광 텍스처 하나를 구분하는 값이다. 원본 텍스처 객체와 곱한 계수가 같으면 같은 텍스처다.
	struct EmissiveTextureKey
	{
		// 원본 텍스처의 Asset::GetInstanceID다. 0이면 원본 없이 흰색 한 픽셀에서 만든다.
		std::uint64_t sourceInstanceID = 0;
		// 선형 RGB 발광 계수다. glTF 로더가 0~1 범위를 확인한 값이라 NaN이 없다.
		float red = 0.0f;
		float green = 0.0f;
		float blue = 0.0f;

		auto operator<=>(const EmissiveTextureKey&) const = default;
	};

	std::map<std::pair<std::string, TextureColorSpace>, std::shared_ptr<const Texture2D>> textures;
	// 정규화한 절대 경로를 차폐, 금속성-거칠기 순서로 묶는다. 빈 키는 입력 없음이다.
	std::map<std::pair<std::string, std::string>, std::shared_ptr<const Texture2D>> ormTextures;
	std::map<EmissiveTextureKey, std::shared_ptr<const Texture2D>> emissiveTextures;
	// LoadMaterialTexture의 캐시다. 텍스처 캐시가 있으면 BC7 텍스처, 없으면 textures와 같은 PNG 텍스처 객체다.
	std::map<std::pair<std::string, TextureColorSpace>, std::shared_ptr<const Texture2D>> materialTextures;
	// 재질이 쓰는 텍스처만 압축하려고 재질 경로에서만 기록한다. 리임포트로 텍스처를 지워도 입력 경로는 그대로라 남긴다.
	std::set<TextureCacheSource> materialTextureSources;
	// 텍스처 캐시를 찾을 때와 만들 때 함께 쓰는 원본 해시 기록이다.
	TextureSourceHashes textureSourceHashes;
	bool hasWarnedTextureCacheMiss = false;
	// 정규화한 절대 경로의 캐시 키에서 그 파일로 만든 큐브로 가는 캐시다.
	std::unordered_map<std::string, std::shared_ptr<const TextureCube>> textureCubes;
	// 원본 큐브 경로의 캐시 키에서 그 큐브로 구운 결과로 가는 캐시다.
	std::unordered_map<std::string, std::shared_ptr<const BakedEnvironment>> bakedEnvironments;
	// 굽기에 실패한 원본 큐브 경로의 캐시 키다. 매 프레임 불려도 같은 원본을 다시 굽거나 로그를 쌓지 않게 한다.
	std::unordered_set<std::string> failedBakedEnvironments;

	// 폰트
public:
	/**
	 * 저장소 루트 기준 UTF-8 상대 경로의 폰트 원본 바이트를 읽고 같은 정규화 경로 요청에 재사용한다.
	 * 파일을 읽을 수 없거나 비어 있으면 로그를 남기고 nullptr를 반환한다. 폰트 형식 검증은 사용하는 쪽에서 한다.
	 */
	[[nodiscard]] std::shared_ptr<const Font> LoadFont(std::string_view relativePath);

private:
	std::unordered_map<std::string, std::shared_ptr<const Font>> fonts;

	// 오디오 클립
public:
	/** 저장소 루트 기준 UTF-8 경로의 WAV를 디코딩하고 같은 경로 요청에 재사용한다. 경로 해석, 읽기 또는 디코딩에 실패하면 nullptr를 반환한다. */
	[[nodiscard]] std::shared_ptr<const AudioClip> LoadAudioClip(std::string_view relativePath);

private:
	std::unordered_map<std::string, std::shared_ptr<const AudioClip>> audioClips;

	// 파티클 효과
public:
	/**
	 * 파티클 파일(.particle.json)로 효과를 만든다. 같은 파일은 처음 만든 객체를 돌려준다.
	 * 이름이 .particle.json으로 끝나지 않거나, 경로를 해석하지 못하거나, 파일이 틀렸거나, 적힌 텍스처를 불러오지 못하면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const ParticleEffect> LoadParticleEffect(std::string_view relativePath);

	/**
	 * 파티클 파일을 다시 읽어, 이미 불러온 효과면 같은 객체의 값만 바꾸고 그 객체를 돌려준다. 쥔 곳은 다시 지정하지 않아도 된다.
	 * 메인 스레드에서 프레임 사이에 부른다. 아직 불러오지 않았으면 처음 불러온다.
	 * 파일이나 적힌 텍스처를 다시 읽지 못하면 로그를 남기고 값과 텍스처를 바꾸지 않은 채 nullptr를 반환한다.
	 */
	std::shared_ptr<const ParticleEffect> ReloadParticleEffectFile(std::string_view relativePath);

private:
	// 파티클 파일의 캐시 키에서 그 파일로 만든 효과로 가는 캐시다. ReloadParticleEffectFile이 값을 바꾸므로 const가 아니다.
	std::unordered_map<std::string, std::shared_ptr<ParticleEffect>> particleEffects;

	// 시퀀스
public:
	/**
	 * 시퀀스 파일(.sequence.json)을 읽고 애니메이션 구간의 클립을 불러 둔다. 같은 파일은 처음 만든 객체를 돌려준다.
	 * 클립을 불러오지 못한 구간은 경고를 남기고 clipAsset을 비워 둔다(시퀀스는 실패하지 않음).
	 * 이름이 .sequence.json으로 끝나지 않거나, 경로를 해석하지 못하거나, 파일이 틀렸으면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const Sequence> LoadSequence(std::string_view relativePath);

private:
	// 시퀀스 파일의 캐시 키에서 그 파일로 만든 시퀀스로 가는 캐시다.
	std::unordered_map<std::string, std::shared_ptr<const Sequence>> sequences;

	// 스프라이트
public:
	/**
	 * 아틀라스 파일(.spriteatlas.json)을 읽어 칸마다 스프라이트를 만든다. 같은 파일은 처음 만든 객체를 돌려준다.
	 * 이름이 .spriteatlas.json으로 끝나지 않거나, 경로를 해석하지 못하거나, 파일이 틀렸거나, 적힌 텍스처를 불러오지 못하거나,
	 * 텍스처 너비와 높이가 열과 행 수로 나누어떨어지지 않으면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const SpriteAtlas> LoadSpriteAtlas(std::string_view relativePath);

	/**
	 * 스프라이트를 돌려준다. "아틀라스경로|하위이름"이면 아틀라스의 칸이고, 하위 이름 없는 .png 경로면 그림 전체(UV 0~1)를 덮는 스프라이트다.
	 * 같은 경로는 같은 객체다. 아틀라스나 그림을 불러오지 못하거나, 경로 형식이 틀리거나, 그 하위 이름이 없으면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const Sprite> LoadSprite(std::string_view path);

private:
	// 아틀라스 파일의 캐시 키에서 그 파일로 만든 아틀라스로 가는 캐시다. 텍스처를 담으므로 UnloadAssetFile이 모두 버린다.
	std::unordered_map<std::string, std::shared_ptr<const SpriteAtlas>> spriteAtlases;
	// .png 파일의 캐시 키에서 그 그림 전체를 덮는 스프라이트로 가는 캐시다.
	std::unordered_map<std::string, std::shared_ptr<const Sprite>> textureSprites;

	// UI 위젯 트리
public:
	/**
	 * UI 파일(.widget.json)을 읽어 위젯 트리 데이터를 만든다. 같은 파일은 처음 만든 객체를 돌려준다.
	 * 이름이 .widget.json으로 끝나지 않거나, 경로를 해석하지 못하거나, 파일이 틀렸으면 로그를 남기고 nullptr를 반환한다.
	 */
	std::shared_ptr<const WidgetTree> LoadWidgetTree(std::string_view relativePath);

	/**
	 * UI 파일을 다시 읽어, 이미 불러온 트리면 같은 객체의 값만 바꾸고 그 객체를 돌려준다. 쥔 곳은 다시 지정하지 않아도 된다.
	 * 메인 스레드에서 프레임 사이에 부른다. 아직 불러오지 않았으면 처음 불러온다.
	 * 파일을 다시 읽지 못하면 로그를 남기고 값을 바꾸지 않은 채 nullptr를 반환한다.
	 */
	std::shared_ptr<const WidgetTree> ReloadWidgetTreeFile(std::string_view relativePath);

private:
	// UI 파일의 캐시 키에서 그 파일로 만든 데이터로 가는 캐시다. ReloadWidgetTreeFile이 값을 바꾸므로 const가 아니다.
	// 텍스처와 폰트를 담으므로 UnloadAssetFile이 모두 버린다.
	std::unordered_map<std::string, std::shared_ptr<WidgetTree>> widgetTrees;

	// 프리팹
public:
	/**
	 * 저장소 루트 기준 UTF-8 상대 경로에서 프리팹을 불러오고 같은 경로 요청에 재사용한다.
	 * .gltf 경로는 그 모델을 임시 World에 펼쳐 찍은 결과를, 그 밖의 경로는 Prefab 파일(LoadPrefabFile)을 읽고 인스턴스를 펼친 결과를 돌려준다.
	 * 인스턴스가 순환하면(불러오는 중인 Prefab을 다시 요청하면) 실패한다.
	 * glTF는 임시 World를 쓰므로 JoltRuntime 초기화 뒤 메인 스레드에서 부른다. 읽기나 참조된 에셋 로드에 실패하면 nullptr를 반환한다.
	 */
	[[nodiscard]] std::shared_ptr<const Prefab> LoadPrefab(std::string_view relativePath);

private:
	// 파일 경로 키에서 그 파일을 완성된 객체 상태로 바꾼 결과로 가는 캐시다.
	std::unordered_map<std::string, std::shared_ptr<const Prefab>> prefabs;
	// 지금 불러오는 중인 Prefab의 캐시 키다. 인스턴스가 자기 자신을 다시 담는 순환을 찾는다. 불러오기가 끝나면 성공과 실패 모두 빠진다.
	std::unordered_set<std::string> loadingPrefabs;

	// 다시 읽기
public:
	/**
	 * 저장소 루트 기준 UTF-8 경로의 파일로 만든 캐시와 그 파일을 담았을 수 있는 캐시를 버려, 다음 Load가 파일을 다시 읽게 한다.
	 * 이미 나눠 준 객체는 쥔 곳에서 그대로 살아 있고 내용도 바뀌지 않는다. 쥔 곳을 새 객체로 바꾸는 일은 부르는 쪽이 한다.
	 * 쥔 곳이 남으면 저장할 때 같은 객체로 다시 얻지 못해 실패하므로, 부른 뒤에는 World를 다시 읽는다. 에디터 안의 값 편집에는 Reload...File을 쓴다.
	 * 메인 스레드에서 프레임 사이에 부른다. 경로를 해석하지 못하면 아무것도 버리지 않고 false를 반환한다.
	 */
	bool UnloadAssetFile(std::string_view relativePath);

	// 없는 에셋
public:
	/**
	 * 저장 파일이 가리킨 에셋을 읽지 못했을 때 그 자리를 지킬 Missing 객체를 돌려준다. 내용은 비어 있고 경로만 보관한다.
	 * 같은 타입과 경로(Texture2D는 색 공간까지)면 같은 객체이며, 이 매니저의 수명 동안 보관한다. 처음 만들 때 경고를 한 번 남긴다.
	 * AssetType은 저장할 수 있는 11개 타입(StaticMesh, Material, Texture2D, TextureCube, Model, AudioClip, ParticleEffect, Font, WidgetTree, Sprite, Sequence) 중 하나다.
	 * textureColorSpace는 Texture2D만 쓰고 다른 타입은 무시한다. 경로를 정리하지 못하거나 Texture2D의 색 공간이 없으면 nullptr를 반환한다.
	 */
	template <typename AssetType>
	std::shared_ptr<const AssetType> GetMissingAsset(std::string_view path, std::optional<TextureColorSpace> textureColorSpace);

private:
	// (타입, 경로 키, 텍스처 색 공간)에서 Missing 객체로 가는 캐시다. 하위 에셋은 "파일 키|하위 이름"을 키로 쓰고, Texture2D가 아니면 색 공간은 nullopt다.
	std::map<std::tuple<std::type_index, std::string, std::optional<TextureColorSpace>>, std::shared_ptr<const Asset>> missingAssets;
};
