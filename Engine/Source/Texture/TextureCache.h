#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

struct TexturePixelData;

/** 캐시 파일의 종류다. 파일 이름의 끝(.srgb, .linear, .orm)과 압축 형식을 정한다. */
enum class TextureCacheKind
{
	// 색 텍스처(baseColor, 발광). BC7 sRGB로 압축한다.
	SRGB,
	// 데이터 텍스처(노멀, ORM 파일, 털 마스크). BC7 UNorm으로 압축한다.
	Linear,
	// 차폐와 금속성-거칠기 두 원본을 합친 텍스처. BC7 UNorm으로 압축한다.
	ORM
};

/** 캐시할 텍스처의 입력이다. 캐시 키는 원본 파일의 내용과 kind로만 정해지며 경로는 키에 들어가지 않는다. */
struct TextureCacheSource
{
	TextureCacheKind kind = TextureCacheKind::SRGB;
	// 저장소 루트 기준 UTF-8 상대 경로다. ORM이면 차폐 이미지이며 없으면 빈 문자열이다.
	std::string path;
	// ORM의 금속성-거칠기 이미지다. 없거나 ORM이 아니면 빈 문자열이다.
	std::string secondPath;

	auto operator<=>(const TextureCacheSource&) const = default;
};

enum class TextureCacheBuildResult
{
	Built,
	AlreadyCached,
	// 원본 크기가 4의 배수가 아니라 압축하지 않았다. 읽는 쪽은 원본 PNG를 쓴다.
	Skipped,
	Failed
};

/** 여러 텍스처를 빌드한 결과별 개수다. */
struct TextureCacheBuildSummary
{
	std::size_t built = 0;
	std::size_t alreadyCached = 0;
	std::size_t skipped = 0;
	std::size_t failed = 0;
};

/** 원본 파일 내용의 SHA-256 해시다. */
using TextureSourceHash = std::array<std::uint8_t, 32>;

/**
 * 원본 파일의 내용 해시를 (경로, 크기, 수정 시각)으로 기억해, 바뀌지 않은 파일을 다시 읽지 않게 한다.
 * 기록은 DerivedDataCache/Textures/<버전>/SourceHashes에 한 줄씩 이어 쓰고 처음 GetHash에서 읽는다. 지워도 다시 해시할 뿐이다.
 * 내용이 바뀌었는데 크기와 수정 시각이 같으면 알아채지 못한다.
 */
class TextureSourceHashes
{
public:
	/** 저장소 루트 기준 경로 파일의 해시를 구한다. 빈 경로는 0으로 채운 해시다. 파일을 읽지 못하면 로그를 남기고 false를 반환한다. */
	bool GetHash(std::string_view relativePath, TextureSourceHash& outHash);

private:
	struct Entry
	{
		std::uintmax_t size = 0;
		// std::filesystem::file_time_type의 틱 수다.
		std::int64_t modifiedTime = 0;
		TextureSourceHash hash{};
	};

	void LoadRecord();
	void AppendRecord(const std::string& pathKey, const Entry& entry);

	bool isLoaded = false;
	// 정규화한 상대 경로에서 마지막으로 기록한 값으로 간다.
	std::unordered_map<std::string, Entry> entries;
};

struct ID3D11Device;

namespace TextureCache
{
	/** source의 원본 해시로 캐시 파일의 절대 경로를 구한다. 원본을 읽거나 해시하지 못하면 로그를 남기고 false를 반환한다. */
	bool GetCachePath(const TextureCacheSource& source, TextureSourceHashes& hashes, std::filesystem::path& outPath);

	/**
	 * 캐시 DDS를 읽어 kind에 맞는 BC7 형식과 밉 전체의 TexturePixelData로 옮긴다. 파일이 없으면 로그 없이 false를 반환한다.
	 * 읽지 못하거나 형식이 kind와 맞지 않거나 2D 한 장이 아니면 로그를 남기고 false를 반환한다. 성공해야 outData를 바꾼다.
	 */
	bool Load(const std::filesystem::path& cachePath, TextureCacheKind kind, TexturePixelData& outData);
}

/** 텍스처 캐시 파일을 만든다. 압축에만 쓰는 D3D11 장치를 소유하며, 장치를 만들지 못하면 CPU로 압축한다. */
class TextureCacheBuilder
{
public:
	/** hashes는 빌더보다 오래 살아야 한다. */
	explicit TextureCacheBuilder(TextureSourceHashes& hashes);
	~TextureCacheBuilder();

	TextureCacheBuilder(const TextureCacheBuilder&) = delete;
	TextureCacheBuilder& operator=(const TextureCacheBuilder&) = delete;

	/**
	 * 캐시 파일이 없으면 원본을 읽어 밉 전체를 만들고 BC7로 압축해 DDS로 쓴다. 메인 스레드를 막는다.
	 * 실패하면 로그를 남기고 Failed를 반환하며 캐시 파일을 남기지 않는다.
	 */
	TextureCacheBuildResult Build(const TextureCacheSource& source);

private:
	TextureSourceHashes& hashes;
	// 소유한 참조 하나다. 소멸자에서 Release한다. nullptr이면 CPU로 압축한다.
	ID3D11Device* device = nullptr;
};
