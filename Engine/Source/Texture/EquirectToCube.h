#pragma once

#include <cstdint>

struct TexturePixelData;

/** equirect 이미지 너비로 큐브 한 면의 크기를 정한다. 너비 / 2를 2의 거듭제곱으로 내린 값이며 32~2048로 제한한다. */
std::uint32_t GetEquirectCubeFaceSize(std::uint32_t equirectWidth);

/**
 * equirect 이미지(RGBA32Float, 면 1개, 밉 1장)를 한 변이 faceSize인 큐브(RGBA16Float, 면 6개, 밉 1장)로 바꾼다.
 * 실패하면 outCube를 유지하고 오류를 기록한 뒤 false를 반환한다.
 */
bool ConvertEquirectToCube(const TexturePixelData& equirect, std::uint32_t faceSize, TexturePixelData& outCube);
