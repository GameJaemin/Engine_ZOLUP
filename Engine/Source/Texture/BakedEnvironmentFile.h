#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>

struct TexturePixelData;

/**
 * 원본 큐브 파일 sourcePath(절대 경로)의 구운 환경 파일(.ibl)을 쓴다. 파일은 원본 옆에 원본 이름 뒤 .ibl을 붙인 이름이다(Sky.hdr -> Sky.hdr.ibl).
 * 배치는 원본 내용 SHA-256 해시(32바이트) 다음에 반사와 확산 큐브를 차례로 한 변(uint32), 밉 수(uint32), 픽셀(RGBA16Float, 면 0의 밉 0부터)로 담는다.
 * 두 큐브는 유효한 RGBA16Float 6면이어야 한다. 실패하면 로그를 남기고 false이며 기존 파일은 그대로다.
 */
bool SaveBakedEnvironmentFile(const std::filesystem::path& sourcePath, const std::array<std::uint8_t, 32>& sourceHash, const TexturePixelData& specular, const TexturePixelData& diffuse);

/**
 * 원본 큐브 파일 sourcePath(절대 경로)의 구운 환경 파일을 읽는다. 크기가 맞지 않거나 남는 바이트가 있으면 로그를 남기고 false이며 출력은 바꾸지 않는다.
 * 구운 파일이 없으면 로그 없이 false다.
 * 읽은 큐브가 BakedEnvironment 규칙(확산 밉 1개 등)을 지키는지는 BakedEnvironment::Initialize가 확인한다.
 */
bool LoadBakedEnvironmentFile(const std::filesystem::path& sourcePath, std::array<std::uint8_t, 32>& outSourceHash, TexturePixelData& outSpecular, TexturePixelData& outDiffuse);

/** 원본 큐브 파일의 구운 환경 파일이 쓸 수 있는 상태인지 나타낸다. */
enum class BakedEnvironmentFileStatus
{
	Missing,	// 구운 파일이 없다
	Stale,		// 구운 파일이 있지만 원본 해시가 다르거나 읽을 수 없다
	UpToDate,	// 지금 원본으로 구운 파일이고 읽을 수 있다
};

/**
 * 원본 큐브 파일 sourcePath(절대 경로)의 구운 환경 파일 상태다. sourceHash는 지금 원본 내용의 SHA-256 해시다.
 * 구운 파일을 끝까지 읽으므로 매 프레임 부르지 않는다. 읽지 못하면 로그가 남는다.
 */
BakedEnvironmentFileStatus GetBakedEnvironmentFileStatus(const std::filesystem::path& sourcePath, const std::array<std::uint8_t, 32>& sourceHash);

/**
 * 원본 큐브 파일 sourcePath(절대 경로)의 구운 환경 파일이 마지막으로 바뀐 시각이다. 파일이 없거나 시각을 읽지 못하면 nullopt다.
 * 파일을 열지 않는다. 구운 파일이 바뀌었는지 알아채는 신호로 쓰고, 원본과 맞는지는 GetBakedEnvironmentFileStatus로 확인한다.
 */
std::optional<std::filesystem::file_time_type> GetBakedEnvironmentFileWriteTime(const std::filesystem::path& sourcePath);
