#include "BakedEnvironmentFile.h"

#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Texture/TexturePixelData.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	// RGBA16Float 텍셀 하나의 바이트 수다. 파일에는 이 형식만 담는다.
	constexpr std::size_t BytesPerTexel = 8;
	// 읽을 때 받는 큐브 한 변의 상한이다. 깨진 파일이 큰 메모리를 요구하지 않게 한다.
	constexpr std::uint32_t MaxCubeSize = 16384;

	std::string PathToText(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}

	/** 값의 바이트를 그대로 bytes 끝에 붙인다. */
	template <typename Value>
	void AppendValue(std::vector<std::byte>& bytes, const Value& value)
	{
		const std::span<const std::byte> valueBytes = std::as_bytes(std::span(&value, 1));
		bytes.insert(bytes.end(), valueBytes.begin(), valueBytes.end());
	}

	/** bytes의 offset 위치에서 값을 읽고 offset을 넘긴다. 남은 바이트가 모자라면 false이고 아무것도 바꾸지 않는다. */
	template <typename Value>
	bool ReadValue(std::span<const std::byte> bytes, std::size_t& offset, Value& outValue)
	{
		if (bytes.size() - offset < sizeof(Value)) { return false; }

		std::memcpy(&outValue, bytes.data() + offset, sizeof(Value));
		offset += sizeof(Value);
		return true;
	}

	/** 한 변 size, 밉 mipLevels인 RGBA16Float 6면 큐브의 픽셀 바이트 수다. 밉 수가 1x1까지 줄인 수보다 많으면 nullopt다. */
	std::optional<std::size_t> GetCubePixelBytes(std::uint32_t size, std::uint32_t mipLevels)
	{
		std::size_t faceBytes = 0;
		for (std::uint32_t mip = 0; mip < mipLevels; ++mip)
		{
			// 앞 밉이 이미 1이면 더 줄일 수 없으므로 밉 수가 너무 많은 것이다.
			if (mip > 0)
			{
				const std::uint32_t previousMipSize = size >> (mip - 1);
				if (previousMipSize <= 1) { return std::nullopt; }
			}
			const std::size_t mipSize = std::max(1u, size >> mip);
			faceBytes += mipSize * mipSize * BytesPerTexel;
		}
		return faceBytes * 6;
	}

	/** 한 변, 밉 수, 픽셀 순서로 큐브 하나를 붙인다. cube는 유효한 RGBA16Float 6면이어야 한다. */
	void AppendCube(std::vector<std::byte>& bytes, const TexturePixelData& cube)
	{
		AppendValue(bytes, cube.width);
		AppendValue(bytes, cube.mipLevels);
		bytes.insert(bytes.end(), cube.pixels.begin(), cube.pixels.end());
	}

	/** offset 위치에서 큐브 하나를 읽고 offset을 넘긴다. 값이 범위를 벗어나거나 바이트가 모자라면 false다. */
	bool ReadCube(std::span<const std::byte> bytes, std::size_t& offset, TexturePixelData& outCube)
	{
		std::uint32_t size = 0;
		std::uint32_t mipLevels = 0;
		if (!ReadValue(bytes, offset, size) || !ReadValue(bytes, offset, mipLevels)) { return false; }
		if (size == 0 || size > MaxCubeSize || mipLevels == 0) { return false; }

		// 픽셀 배열을 만들기 전에 파일에 그만큼 남아 있는지 확인한다.
		const std::optional<std::size_t> pixelBytes = GetCubePixelBytes(size, mipLevels);
		if (!pixelBytes.has_value()) { return false; }

		const std::size_t remainingBytes = bytes.size() - offset;
		if (remainingBytes < *pixelBytes) { return false; }

		TexturePixelData cube;
		cube.format = TextureFormat::RGBA16Float;
		cube.width = size;
		cube.height = size;
		cube.mipLevels = mipLevels;
		cube.faceCount = 6;
		cube.pixels.assign(bytes.begin() + offset, bytes.begin() + offset + *pixelBytes);
		if (!cube.IsValid()) { return false; }

		offset += *pixelBytes;
		outCube = std::move(cube);
		return true;
	}

	bool IsHalfFloatCube(const TexturePixelData& cube)
	{
		return cube.format == TextureFormat::RGBA16Float && cube.faceCount == 6 && cube.IsValid();
	}

	/** 원본 큐브 파일의 구운 환경 파일 경로다. 예: Sky.hdr -> Sky.hdr.ibl */
	std::filesystem::path GetBakedFilePath(const std::filesystem::path& sourcePath)
	{
		// 확장자를 바꾸지 않고 뒤에 붙인다. Sky.hdr과 Sky.exr이 같은 폴더에 있어도 구운 파일 이름이 겹치지 않는다.
		std::filesystem::path bakedPath = sourcePath;
		bakedPath += ".ibl";
		return bakedPath;
	}
}

bool SaveBakedEnvironmentFile(const std::filesystem::path& sourcePath, const std::array<std::uint8_t, 32>& sourceHash, const TexturePixelData& specular, const TexturePixelData& diffuse)
{
	const std::filesystem::path path = GetBakedFilePath(sourcePath);
	if (!IsHalfFloatCube(specular) || !IsHalfFloatCube(diffuse))
	{
		Log::Write(LogLevel::Error, "BakedEnvironmentFile", "Cubes must be valid RGBA16Float with six faces: " + PathToText(path));
		return false;
	}

	std::vector<std::byte> bytes;
	bytes.reserve(sizeof(sourceHash) + specular.pixels.size() + diffuse.pixels.size() + 4 * sizeof(std::uint32_t));
	AppendValue(bytes, sourceHash);
	AppendCube(bytes, specular);
	AppendCube(bytes, diffuse);

	if (!FileHelper::WriteAllBytes(path, bytes))
	{
		Log::Write(LogLevel::Error, "BakedEnvironmentFile", "Failed to write baked environment file: " + PathToText(path));
		return false;
	}
	return true;
}

bool LoadBakedEnvironmentFile(const std::filesystem::path& sourcePath, std::array<std::uint8_t, 32>& outSourceHash, TexturePixelData& outSpecular, TexturePixelData& outDiffuse)
{
	const std::filesystem::path path = GetBakedFilePath(sourcePath);

	// 없는 파일은 아직 굽지 않은 정상 상태다. 무엇을 알릴지는 부르는 쪽이 정하므로 로그 없이 false다.
	std::error_code error;
	if (!std::filesystem::is_regular_file(path, error)) { return false; }

	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(path, bytes))
	{
		Log::Write(LogLevel::Error, "BakedEnvironmentFile", "Failed to read baked environment file: " + PathToText(path));
		return false;
	}

	// 모두 읽은 뒤에만 출력에 옮겨 실패해도 출력이 일부만 바뀌지 않게 한다.
	std::size_t offset = 0;
	std::array<std::uint8_t, 32> sourceHash{};
	TexturePixelData specular;
	TexturePixelData diffuse;
	if (!ReadValue(std::span<const std::byte>(bytes), offset, sourceHash) ||
		!ReadCube(bytes, offset, specular) ||
		!ReadCube(bytes, offset, diffuse) ||
		offset != bytes.size())
	{
		Log::Write(LogLevel::Error, "BakedEnvironmentFile", std::format("Invalid baked environment file ({} bytes): {}", bytes.size(), PathToText(path)));
		return false;
	}

	outSourceHash = sourceHash;
	outSpecular = std::move(specular);
	outDiffuse = std::move(diffuse);
	return true;
}

BakedEnvironmentFileStatus GetBakedEnvironmentFileStatus(const std::filesystem::path& sourcePath, const std::array<std::uint8_t, 32>& sourceHash)
{
	// 없는 파일은 오류가 아니므로 읽기 전에 먼저 가려 로그를 남기지 않는다.
	std::error_code error;
	if (!std::filesystem::is_regular_file(GetBakedFilePath(sourcePath), error)) { return BakedEnvironmentFileStatus::Missing; }

	// 끝까지 읽어 본다. 해시가 같아도 깨진 파일은 게임이 읽지 못하므로 낡음으로 본다.
	std::array<std::uint8_t, 32> bakedHash{};
	TexturePixelData specular;
	TexturePixelData diffuse;
	if (!LoadBakedEnvironmentFile(sourcePath, bakedHash, specular, diffuse)) { return BakedEnvironmentFileStatus::Stale; }

	return bakedHash == sourceHash ? BakedEnvironmentFileStatus::UpToDate : BakedEnvironmentFileStatus::Stale;
}

std::optional<std::filesystem::file_time_type> GetBakedEnvironmentFileWriteTime(const std::filesystem::path& sourcePath)
{
	std::error_code error;
	const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(GetBakedFilePath(sourcePath), error);
	if (error) { return std::nullopt; }
	return writeTime;
}
