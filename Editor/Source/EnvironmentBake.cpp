#include "EnvironmentBake.h"

#include "AssetManager.h"
#include "Core/FileHelper.h"
#include "Core/Hash.h"
#include "Core/Log.h"
#include "Image/HDRImageLoader.h"
#include "Paths.h"
#include "Texture/BakedEnvironmentFile.h"
#include "Texture/EnvironmentBaker.h"
#include "Texture/EquirectToCube.h"
#include "Texture/TexturePixelData.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <vector>

bool BakeEnvironmentFile(std::string_view sourceAssetPath)
{
	const auto fail = [sourceAssetPath](const char* step)
	{
		Log::Write(LogLevel::Error, "EnvironmentBake", std::format("Failed to bake environment ({}): {}", step, sourceAssetPath));
		return false;
	};
	const auto startTime = std::chrono::steady_clock::now();

	std::filesystem::path sourcePath;
	if (!Paths::GetAbsolutePath(sourceAssetPath, sourcePath)) { return fail("resolve path"); }

	// 한 번 읽은 바이트로 해시와 굽기를 모두 한다. 캐시된 큐브는 디스크의 파일과 다를 수 있어 쓰지 않는다.
	std::vector<std::byte> sourceBytes;
	if (!FileHelper::ReadAllBytes(sourcePath, sourceBytes)) { return fail("read source"); }

	std::array<std::uint8_t, 32> sourceHash{};
	if (!HashSHA256(sourceBytes, sourceHash)) { return fail("hash source"); }

	TexturePixelData equirect;
	if (!HDRImageLoader::LoadHDRImageMemory(sourceBytes, equirect)) { return fail("decode source"); }

	TexturePixelData cube;
	if (!ConvertEquirectToCube(equirect, GetEquirectCubeFaceSize(equirect.width), cube)) { return fail("convert to cube"); }

	TexturePixelData specular;
	TexturePixelData diffuse;
	if (!EnvironmentBaker::Bake(cube, specular, diffuse)) { return fail("bake"); }

	if (!SaveBakedEnvironmentFile(sourcePath, sourceHash, specular, diffuse)) { return fail("save"); }

	// 엔진이 기억한 이전 결과나 실패 기록을 지워 다음 프레임부터 새 파일을 읽게 한다.
	AssetManager::Get().UnloadBakedEnvironment(sourceAssetPath);

	const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count();
	Log::Write(LogLevel::Info, "EnvironmentBake", std::format("Baked environment '{}' in {} ms", sourceAssetPath, milliseconds));
	return true;
}

std::optional<BakedEnvironmentFileStatus> CheckBakedEnvironmentFile(std::string_view sourceAssetPath)
{
	std::filesystem::path sourcePath;
	std::vector<std::byte> sourceBytes;
	std::array<std::uint8_t, 32> sourceHash{};
	if (!Paths::GetAbsolutePath(sourceAssetPath, sourcePath) ||
		!FileHelper::ReadAllBytes(sourcePath, sourceBytes) ||
		!HashSHA256(sourceBytes, sourceHash))
	{
		Log::Write(LogLevel::Error, "EnvironmentBake", std::format("Failed to read environment source: {}", sourceAssetPath));
		return std::nullopt;
	}

	return GetBakedEnvironmentFileStatus(sourcePath, sourceHash);
}
