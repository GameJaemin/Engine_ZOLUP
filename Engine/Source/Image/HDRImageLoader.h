#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

struct TexturePixelData;

namespace HDRImageLoader
{
	/**
	 * Radiance HDR(.hdr) 파일을 RGBA32Float, 밉 1장, 면 1개인 픽셀 데이터로 읽는다. 알파는 1이고 위쪽 행부터 저장한다.
	 * 성공하면 outData에 저장하고 true를 반환한다. 실패하면 outData를 유지하고 오류를 기록한 뒤 false를 반환한다.
	 */
	bool LoadHDRImageFile(const std::filesystem::path& path, TexturePixelData& outData);

	/**
	 * 메모리에 있는 Radiance HDR(.hdr) 파일 내용을 읽는다. 결과와 실패 처리는 LoadHDRImageFile과 같다.
	 * 경로를 모르므로 실패 로그에 파일 이름은 없다.
	 */
	bool LoadHDRImageMemory(std::span<const std::byte> bytes, TexturePixelData& outData);
}
