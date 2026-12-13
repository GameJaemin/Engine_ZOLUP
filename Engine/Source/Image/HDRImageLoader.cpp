#include "HDRImageLoader.h"

#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Texture/TexturePixelData.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	/** 헤더와 해상도 줄을 읽은 결과다. */
	struct HDRHeader
	{
		// 픽셀 단위 크기다. 둘 다 0보다 크다.
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		// 해상도 줄 바로 다음, 첫 행의 픽셀 데이터가 시작하는 바이트 위치다.
		std::size_t pixelOffset = 0;
	};

	/**
	 * inOutOffset부터 '\n' 앞까지를 한 줄로 읽고 inOutOffset을 다음 줄의 시작으로 옮긴다. 줄 끝의 '\r'은 뺀다.
	 * '\n'이 없으면 false를 반환하고 출력값을 바꾸지 않는다. outLine은 bytes를 가리키므로 bytes보다 오래 쓰지 않는다.
	 */
	bool ReadLine(std::span<const std::byte> bytes, std::size_t& inOutOffset, std::string_view& outLine)
	{
		for (std::size_t index = inOutOffset; index < bytes.size(); ++index)
		{
			if (bytes[index] != std::byte{ '\n' }) { continue; }

			std::size_t lineEnd = index;
			if (lineEnd > inOutOffset && bytes[lineEnd - 1] == std::byte{ '\r' }) { --lineEnd; }

			outLine = std::string_view(reinterpret_cast<const char*>(bytes.data() + inOutOffset), lineEnd - inOutOffset);
			inOutOffset = index + 1;
			return true;
		}
		return false;
	}

	/**
	 * 서명 줄(#?RADIANCE 또는 #?RGBE), 빈 줄까지의 헤더, 해상도 줄을 확인한다.
	 * FORMAT=32-bit_rle_rgbe가 있어야 하고 해상도는 "-Y 높이 +X 너비" 모양만 받는다.
	 * 실패하면 이유를 기록하고 false를 반환하며 outHeader는 바꾸지 않는다.
	 */
	bool ReadHDRHeader(std::span<const std::byte> bytes, HDRHeader& outHeader)
	{
		std::size_t offset = 0;
		std::string_view line;
		if (!ReadLine(bytes, offset, line) || (line != "#?RADIANCE" && line != "#?RGBE"))
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "Missing HDR signature");
			return false;
		}

		// 헤더는 빈 줄에서 끝난다. FORMAT만 확인하고 EXPOSURE 같은 다른 줄은 무시한다.
		constexpr std::string_view formatKey = "FORMAT=";
		bool hasFormat = false;
		while (true)
		{
			if (!ReadLine(bytes, offset, line))
			{
				Log::Write(LogLevel::Error, "HDRImageLoader", "HDR header has no end");
				return false;
			}
			if (line.empty()) { break; }
			if (!line.starts_with(formatKey)) { continue; }

			// 같은 칸에 올 수 있는 32-bit_rle_xyze는 XYZ 색공간이라 받지 않는다.
			if (line.substr(formatKey.size()) != "32-bit_rle_rgbe")
			{
				Log::Write(LogLevel::Error, "HDRImageLoader", "Unsupported HDR format: " + std::string(line));
				return false;
			}
			hasFormat = true;
		}
		if (!hasFormat)
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "HDR header has no FORMAT line");
			return false;
		}

		std::string_view resolution;
		if (!ReadLine(bytes, offset, resolution))
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "Missing HDR resolution line");
			return false;
		}

		// 공백으로 나눈 다음 토막을 꺼내고 resolution에서 뺀다. 남은 토막이 없으면 빈 문자열이다.
		const auto takeToken = [&resolution]()
		{
			const std::size_t tokenBegin = resolution.find_first_not_of(' ');
			if (tokenBegin == std::string_view::npos)
			{
				resolution = std::string_view();
				return std::string_view();
			}
			resolution.remove_prefix(tokenBegin);

			const std::size_t tokenEnd = (std::min)(resolution.find(' '), resolution.size());
			const std::string_view token = resolution.substr(0, tokenEnd);
			resolution.remove_prefix(tokenEnd);
			return token;
		};

		// 부호 없는 10진수 전체가 0보다 크고 uint32 범위 안이면 읽는다.
		const auto parseSize = [](std::string_view token, std::uint32_t& outSize)
		{
			std::uint32_t value = 0;
			const char* tokenEnd = token.data() + token.size();
			const auto [parsedEnd, error] = std::from_chars(token.data(), tokenEnd, value);
			if (error != std::errc() || parsedEnd != tokenEnd || value == 0) { return false; }
			outSize = value;
			return true;
		};

		// "-Y 높이 +X 너비"는 위쪽 행부터, 각 행은 왼쪽 픽셀부터 저장된 표준 방향이다.
		std::uint32_t height = 0;
		std::uint32_t width = 0;
		const bool isStandardResolution = takeToken() == "-Y" && parseSize(takeToken(), height)
			&& takeToken() == "+X" && parseSize(takeToken(), width)
			&& takeToken().empty();
		if (!isStandardResolution)
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "Unsupported HDR resolution line");
			return false;
		}

		outHeader.width = width;
		outHeader.height = height;
		outHeader.pixelOffset = offset;
		return true;
	}

	/**
	 * inOutOffset부터 width 픽셀짜리 행 하나를 읽어 outRGBE에 픽셀마다 R, G, B, E 순서로 채우고 inOutOffset을 다음 행 시작으로 옮긴다.
	 * outRGBE의 크기는 width * 4여야 한다. 압축하지 않은 행과 새 RLE 압축 행을 받는다.
	 * 데이터가 모자라거나 압축 행이 잘못되면 이유를 기록하고 false를 반환한다. 이때 inOutOffset은 그대로이고 outRGBE는 일부 바뀔 수 있다.
	 */
	bool ReadHDRScanline(std::span<const std::byte> bytes, std::size_t& inOutOffset, std::uint32_t width, std::span<std::uint8_t> outRGBE)
	{
		const std::size_t rowSize = static_cast<std::size_t>(width) * 4;
		if (outRGBE.size() != rowSize || inOutOffset > bytes.size())
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "Invalid HDR scanline arguments");
			return false;
		}

		std::size_t offset = inOutOffset;
		const auto readByte = [&bytes, &offset](std::uint8_t& outValue)
		{
			if (offset >= bytes.size()) { return false; }
			outValue = std::to_integer<std::uint8_t>(bytes[offset]);
			++offset;
			return true;
		};

		// 새 RLE 행은 2, 2와 너비(상위 바이트의 최상위 비트는 0)로 시작한다. 너비가 8~32767일 때만 쓸 수 있다.
		const bool canUseRLE = width >= 8 && width <= 0x7fff && bytes.size() - offset >= 4;
		const bool isRLE = canUseRLE
			&& bytes[offset] == std::byte{ 2 } && bytes[offset + 1] == std::byte{ 2 }
			&& (std::to_integer<std::uint8_t>(bytes[offset + 2]) & 0x80) == 0;

		if (!isRLE)
		{
			// 압축하지 않은 행이다. RGBE 4바이트 픽셀이 width개 이어진다.
			if (bytes.size() - offset < rowSize)
			{
				Log::Write(LogLevel::Error, "HDRImageLoader", "HDR scanline is truncated");
				return false;
			}
			for (std::size_t index = 0; index < rowSize; ++index)
			{
				outRGBE[index] = std::to_integer<std::uint8_t>(bytes[offset + index]);
			}
			inOutOffset = offset + rowSize;
			return true;
		}

		const std::uint32_t encodedWidth = (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 8) | std::to_integer<std::uint32_t>(bytes[offset + 3]);
		if (encodedWidth != width)
		{
			Log::Write(LogLevel::Error, "HDRImageLoader", "HDR scanline width does not match the image width");
			return false;
		}
		offset += 4;

		// 채널(R, G, B, E)마다 width개의 값을 구간 단위로 풀어 픽셀 위치에 끼워 넣는다.
		for (std::size_t channel = 0; channel < 4; ++channel)
		{
			std::uint32_t x = 0;
			while (x < width)
			{
				std::uint8_t count = 0;
				if (!readByte(count))
				{
					Log::Write(LogLevel::Error, "HDRImageLoader", "HDR scanline is truncated");
					return false;
				}

				const std::uint32_t remainingWidth = width - x;
				if (count > 128)
				{
					// 반복 구간: 다음 값 하나를 count - 128번 쓴다.
					const std::uint32_t runLength = count - 128u;
					std::uint8_t value = 0;
					if (runLength > remainingWidth)
					{
						Log::Write(LogLevel::Error, "HDRImageLoader", "Invalid HDR run length");
						return false;
					}
					if (!readByte(value))
					{
						Log::Write(LogLevel::Error, "HDRImageLoader", "HDR scanline is truncated");
						return false;
					}
					for (std::uint32_t index = 0; index < runLength; ++index, ++x)
					{
						outRGBE[static_cast<std::size_t>(x) * 4 + channel] = value;
					}
				}
				else
				{
					// 복사 구간: 다음 count개의 값을 그대로 쓴다. 0이면 x가 늘지 않아 끝나지 않으므로 잘못된 데이터로 본다.
					if (count == 0 || count > remainingWidth)
					{
						Log::Write(LogLevel::Error, "HDRImageLoader", "Invalid HDR run length");
						return false;
					}
					for (std::uint32_t index = 0; index < count; ++index, ++x)
					{
						std::uint8_t value = 0;
						if (!readByte(value))
						{
							Log::Write(LogLevel::Error, "HDRImageLoader", "HDR scanline is truncated");
							return false;
						}
						outRGBE[static_cast<std::size_t>(x) * 4 + channel] = value;
					}
				}
			}
		}

		inOutOffset = offset;
		return true;
	}

	/** RGBE 픽셀 하나(4바이트)를 선형 float RGB로 바꾼다. E가 0이면 검정이다. */
	void ConvertRGBEToFloat(std::span<const std::uint8_t, 4> rgbe, std::span<float, 3> outRGB)
	{
		if (rgbe[3] == 0)
		{
			outRGB[0] = 0.0f;
			outRGB[1] = 0.0f;
			outRGB[2] = 0.0f;
			return;
		}

		// 가수 / 256 * 2^(E - 128)을 한 번의 2의 거듭제곱으로 합친 값이다.
		const float scale = std::ldexp(1.0f, static_cast<int>(rgbe[3]) - 136);
		outRGB[0] = rgbe[0] * scale;
		outRGB[1] = rgbe[1] * scale;
		outRGB[2] = rgbe[2] * scale;
	}
}

bool HDRImageLoader::LoadHDRImageMemory(std::span<const std::byte> bytes, TexturePixelData& outData)
{
	const auto logFailure = []() { Log::Write(LogLevel::Error, "HDRImageLoader", "Failed to decode HDR image"); };

	HDRHeader header;
	if (!ReadHDRHeader(bytes, header))
	{
		logFailure();
		return false;
	}

	// 헤더의 크기만 믿고 할당하지 않도록 D3D12 2D 텍스처의 한 변 최대 길이로 제한한다.
	// 결과는 픽셀당 16바이트라 8192 x 4096도 512MB이므로 2k~4k 파노라마를 권장한다.
	constexpr std::uint32_t maxExtent = 16384;
	if (header.width > maxExtent || header.height > maxExtent)
	{
		Log::Write(LogLevel::Error, "HDRImageLoader", std::format("HDR image {}x{} exceeds the {} limit", header.width, header.height, maxExtent));
		logFailure();
		return false;
	}

	constexpr std::size_t bytesPerPixel = 4 * sizeof(float);
	const std::size_t width = header.width;
	std::vector<std::byte> pixels(width * header.height * bytesPerPixel);
	std::vector<std::uint8_t> rowRGBE(width * 4);

	std::size_t offset = header.pixelOffset;
	for (std::size_t y = 0; y < header.height; ++y)
	{
		if (!ReadHDRScanline(bytes, offset, header.width, rowRGBE))
		{
			logFailure();
			return false;
		}

		for (std::size_t x = 0; x < width; ++x)
		{
			float rgba[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
			ConvertRGBEToFloat(std::span<const std::uint8_t, 4>(rowRGBE.data() + x * 4, 4), std::span<float, 3>(rgba, 3));

			// std::byte 배열을 float로 바꿔 쓰지 않고 바이트를 복사한다(strict aliasing).
			std::memcpy(pixels.data() + (y * width + x) * bytesPerPixel, rgba, bytesPerPixel);
		}
	}

	// 마지막 행 뒤에 남은 바이트는 확인하지 않는다.
	TexturePixelData data;
	data.format = TextureFormat::RGBA32Float;
	data.width = header.width;
	data.height = header.height;
	data.mipLevels = 1;
	data.faceCount = 1;
	data.pixels = std::move(pixels);
	if (!data.IsValid())
	{
		logFailure();
		return false;
	}

	outData = std::move(data);
	return true;
}

bool HDRImageLoader::LoadHDRImageFile(const std::filesystem::path& path, TexturePixelData& outData)
{
	// 파일 읽기와 내용 해석 중 어느 쪽이 실패해도 경로를 남긴다.
	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(path, bytes) || !LoadHDRImageMemory(bytes, outData))
	{
		const std::u8string pathUtf8 = path.u8string();
		Log::Write(LogLevel::Error, "HDRImageLoader", std::format("Failed to load HDR file '{}'", std::string(pathUtf8.begin(), pathUtf8.end())));
		return false;
	}
	return true;
}
