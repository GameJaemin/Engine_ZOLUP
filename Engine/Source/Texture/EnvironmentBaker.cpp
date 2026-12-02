#include "EnvironmentBaker.h"

#include "Core/Log.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Texture/CubemapUtility.h"
#include "Texture/TexturePixelData.h"

#include <DirectXPackedVector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <utility>
#include <vector>

namespace
{
	// 반사 큐브 밉 0의 최대 한 변이다. 원본이 더 작으면 원본 크기를 쓴다.
	constexpr std::uint32_t SpecularBaseSize = 256;
	// 반사 큐브의 최대 밉 수다. 256이면 256부터 8까지이고 밉 m의 거칠기는 m / 5다.
	constexpr std::uint32_t SpecularMipCount = 6;
	// 반사 텍셀 하나를 구할 때 모으는 표본 수다.
	constexpr std::uint32_t SpecularSampleCount = 64;
	// 확산 큐브의 최대 한 변이다. 확산 빛은 아주 부드러워 작아도 충분하다.
	constexpr std::uint32_t DiffuseSize = 32;

	// 굽기 중에만 쓰는 float 큐브의 밉 하나다.
	struct FloatCubeLevel
	{
		// 한 변의 텍셀 수다.
		std::uint32_t size = 0;
		// +X, -X, +Y, -Y, +Z, -Z 순서다. 텍셀마다 RGBA float 4개이고 위쪽 행부터 저장한다.
		std::array<std::vector<float>, 6> faces;
	};

	/**
	 * cube(RGBA16Float, 6면)의 밉 0을 한 변 min(원본 크기, baseSize)로 줄인 float 큐브와, 그 아래 1x1까지의 밉을 만든다.
	 * outLevels[0]이 가장 크다. 원본 크기가 시작 크기의 배수가 아니면 false이고 outLevels는 바꾸지 않는다.
	 */
	bool BuildFloatMipChain(const TexturePixelData& cube, std::uint32_t baseSize, std::vector<FloatCubeLevel>& outLevels)
	{
		if (cube.format != TextureFormat::RGBA16Float || cube.faceCount != 6 || !cube.IsValid())
		{
			Log::Write(LogLevel::Error, "EnvironmentBaker", "Source cube must be valid RGBA16Float with six faces");
			return false;
		}
		if (baseSize == 0)
		{
			Log::Write(LogLevel::Error, "EnvironmentBaker", "Base size must be at least 1");
			return false;
		}

		// 원본 블록 하나를 텍셀 하나로 평균하므로 원본 크기가 시작 크기로 나누어떨어져야 한다.
		const std::uint32_t sourceSize = cube.width;
		const std::uint32_t firstSize = std::min(sourceSize, baseSize);
		if (sourceSize % firstSize != 0)
		{
			Log::Write(LogLevel::Error, "EnvironmentBaker", std::format("Source cube size {} is not a multiple of base size {}", sourceSize, firstSize));
			return false;
		}
		const std::uint32_t blockSize = sourceSize / firstSize;
		const float blockWeight = 1.0f / static_cast<float>(blockSize * blockSize);

		std::vector<FloatCubeLevel> levels;

		// 첫 밉: 원본 밉 0의 blockSize x blockSize 블록 평균이다. half는 여기서 한 번만 float로 바꾼다.
		FloatCubeLevel first;
		first.size = firstSize;
		for (std::uint32_t face = 0; face < 6; ++face)
		{
			TextureSubresourceLayout layout;
			if (!cube.GetSubresourceLayout(face, 0, layout))
			{
				Log::Write(LogLevel::Error, "EnvironmentBaker", "Failed to compute source cube face layout");
				return false;
			}

			std::vector<float>& texels = first.faces[face];
			texels.assign(static_cast<std::size_t>(firstSize) * firstSize * 4, 0.0f);
			for (std::uint32_t y = 0; y < firstSize; ++y)
			{
				for (std::uint32_t x = 0; x < firstSize; ++x)
				{
					std::array<float, 4> sum{};
					for (std::uint32_t blockY = 0; blockY < blockSize; ++blockY)
					{
						const std::size_t sourceY = static_cast<std::size_t>(y) * blockSize + blockY;
						const std::byte* row = cube.pixels.data() + layout.offset + sourceY * layout.rowPitch;
						for (std::uint32_t blockX = 0; blockX < blockSize; ++blockX)
						{
							const std::size_t sourceX = static_cast<std::size_t>(x) * blockSize + blockX;
							// RGBA16Float 텍셀은 채널마다 2바이트, 모두 8바이트다.
							std::array<DirectX::PackedVector::HALF, 4> halfTexel;
							std::memcpy(halfTexel.data(), row + sourceX * 8, sizeof(halfTexel));
							for (std::size_t channel = 0; channel < 4; ++channel)
							{
								sum[channel] += DirectX::PackedVector::XMConvertHalfToFloat(halfTexel[channel]);
							}
						}
					}

					const std::size_t texel = (static_cast<std::size_t>(y) * firstSize + x) * 4;
					for (std::size_t channel = 0; channel < 4; ++channel)
					{
						texels[texel + channel] = sum[channel] * blockWeight;
					}
				}
			}
		}
		levels.push_back(std::move(first));

		// 나머지 밉: 바로 위 밉의 2x2 평균이다. 위 밉 크기가 홀수면 마지막 행과 열은 빠진다(2의 거듭제곱 크기에서는 생기지 않는다).
		while (levels.back().size > 1)
		{
			const FloatCubeLevel& upper = levels.back();
			FloatCubeLevel lower;
			lower.size = std::max(1u, upper.size / 2);
			for (std::uint32_t face = 0; face < 6; ++face)
			{
				const std::vector<float>& upperTexels = upper.faces[face];
				std::vector<float>& lowerTexels = lower.faces[face];
				lowerTexels.assign(static_cast<std::size_t>(lower.size) * lower.size * 4, 0.0f);
				for (std::uint32_t y = 0; y < lower.size; ++y)
				{
					const std::uint32_t y0 = y * 2;
					const std::uint32_t y1 = y0 + 1;
					for (std::uint32_t x = 0; x < lower.size; ++x)
					{
						const std::uint32_t x0 = x * 2;
						const std::uint32_t x1 = x0 + 1;
						const std::array<std::size_t, 4> sources = {
							(static_cast<std::size_t>(y0) * upper.size + x0) * 4, (static_cast<std::size_t>(y0) * upper.size + x1) * 4,
							(static_cast<std::size_t>(y1) * upper.size + x0) * 4, (static_cast<std::size_t>(y1) * upper.size + x1) * 4 };

						const std::size_t texel = (static_cast<std::size_t>(y) * lower.size + x) * 4;
						for (std::size_t channel = 0; channel < 4; ++channel)
						{
							float sum = 0.0f;
							for (const std::size_t source : sources) { sum += upperTexels[source + channel]; }
							lowerTexels[texel + channel] = sum * 0.25f;
						}
					}
				}
			}
			// upper는 levels 안을 가리키므로 push_back 전에 다 쓴다. push_back이 메모리를 옮기면 upper는 무효가 된다.
			levels.push_back(std::move(lower));
		}

		outLevels = std::move(levels);
		return true;
	}

	/**
	 * level의 face 면 텍셀 (x, y)의 색(RGB)을 읽는다. x, y가 면 밖이면 그 자리가 실제로 놓인 이웃 면의 텍셀을 읽는다.
	 * face는 0~5이고 level.size는 1 이상이어야 한다.
	 */
	Vector3 FetchTexel(const FloatCubeLevel& level, std::uint32_t face, std::int32_t x, std::int32_t y)
	{
		const std::int32_t size = static_cast<std::int32_t>(level.size);
		if (x < 0 || y < 0 || x >= size || y >= size)
		{
			// 면 밖 텍셀의 중심을 면 좌표로 바꾸면 -1~1을 벗어난다. 그 방향이 지나는 실제 면과 위치를 다시 찾는다.
			const float s = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(size) - 1.0f;
			const float t = 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(size) - 1.0f;
			const CubemapUtility::CubeFaceUV neighbor = CubemapUtility::DirectionToFaceUV(CubemapUtility::GetFaceDirection(face, s, t));
			face = neighbor.face;
			// u, v가 1이면 size가 되므로 마지막 텍셀로 제한한다.
			x = std::min(static_cast<std::int32_t>(neighbor.u * static_cast<float>(size)), size - 1);
			y = std::min(static_cast<std::int32_t>(neighbor.v * static_cast<float>(size)), size - 1);
		}

		const std::vector<float>& texels = level.faces[face];
		const std::size_t texel = (static_cast<std::size_t>(y) * level.size + static_cast<std::size_t>(x)) * 4;
		return Vector3{ texels[texel], texels[texel + 1], texels[texel + 2] };
	}

	/** level에서 position 위치의 색(RGB)을 주변 4텍셀 bilinear로 읽는다. 면 밖 텍셀은 이웃 면에서 읽는다. */
	Vector3 SampleLevelBilinear(const FloatCubeLevel& level, const CubemapUtility::CubeFaceUV& position)
	{
		// 텍셀 i의 중심이 i + 0.5이므로 0.5를 빼면 왼쪽 위 텍셀 번호와 그 뒤 텍셀 쪽 비율이 나온다.
		const float px = position.u * static_cast<float>(level.size) - 0.5f;
		const float py = position.v * static_cast<float>(level.size) - 0.5f;
		const float floorX = std::floor(px);
		const float floorY = std::floor(py);
		// 가장자리 반 텍셀에서는 -1이나 size가 되어 FetchTexel이 이웃 면에서 읽는다.
		const std::int32_t x0 = static_cast<std::int32_t>(floorX);
		const std::int32_t y0 = static_cast<std::int32_t>(floorY);
		const float fx = px - floorX;
		const float fy = py - floorY;

		const std::uint32_t face = position.face;
		const Vector3 top = Vector3::Lerp(FetchTexel(level, face, x0, y0), FetchTexel(level, face, x0 + 1, y0), fx);
		const Vector3 bottom = Vector3::Lerp(FetchTexel(level, face, x0, y0 + 1), FetchTexel(level, face, x0 + 1, y0 + 1), fx);
		return Vector3::Lerp(top, bottom, fy);
	}

	/**
	 * levels에서 direction 방향의 색(RGB)을 mip 위치로 읽는다. mip은 소수일 수 있고 0이 가장 큰 밉이다.
	 * mip은 0 ~ 마지막 밉으로 제한하며 NaN은 0으로 본다. levels는 비어 있지 않아야 한다.
	 */
	Vector3 SampleCubeTrilinear(const std::vector<FloatCubeLevel>& levels, const Vector3& direction, float mip)
	{
		// 면과 0~1 위치는 밉 크기와 상관없으므로 한 번만 구한다.
		const CubemapUtility::CubeFaceUV position = CubemapUtility::DirectionToFaceUV(direction);

		const float lastMip = static_cast<float>(levels.size() - 1);
		// NaN은 비교가 거짓이라 0이 된다.
		const float clampedMip = mip > 0.0f ? std::min(mip, lastMip) : 0.0f;
		const std::size_t lower = static_cast<std::size_t>(clampedMip);
		const float fraction = clampedMip - static_cast<float>(lower);

		const Vector3 lowerColor = SampleLevelBilinear(levels[lower], position);
		// 정수 밉이거나 마지막 밉이면 한 장만 읽는다.
		if (fraction <= 0.0f || lower + 1 >= levels.size()) { return lowerColor; }
		return Vector3::Lerp(lowerColor, SampleLevelBilinear(levels[lower + 1], position), fraction);
	}

	/** index번째 표본의 0~1 숫자 두 개다. x는 index / count, y는 index의 비트를 뒤집은 값이라 둘이 고르게 퍼진다(Hammersley 수열). */
	Vector2 Hammersley(std::uint32_t index, std::uint32_t count)
	{
		std::uint32_t bits = index;
		bits = (bits << 16) | (bits >> 16);
		bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1);
		bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
		bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4);
		bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);
		// 2^-32를 곱해 32비트 정수를 0~1로 바꾼다.
		return Vector2{ static_cast<float>(index) / static_cast<float>(count), static_cast<float>(bits) * 2.3283064365386963e-10f };
	}

	/** sample을 GGX(alpha) 분포에 맞는 half 방향(단위 벡터)으로 바꾼다. 법선이 +Z인 좌표계 기준이다. */
	Vector3 ImportanceSampleGGX(const Vector2& sample, float alpha)
	{
		const float phi = 2.0f * Math::Pi * sample.x;
		// GGX 분포의 누적 분포를 거꾸로 풀어 sample.y가 고르게 퍼지면 cosTheta가 GGX 비율로 퍼지게 한다.
		const float alphaSquared = alpha * alpha;
		const float cosTheta = std::sqrt((1.0f - sample.y) / (1.0f + (alphaSquared - 1.0f) * sample.y));
		const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
		return Vector3{ sinTheta * std::cos(phi), sinTheta * std::sin(phi), cosTheta };
	}

	/**
	 * normal 방향, roughness(0~1)인 표면의 반사 색(RGB)을 levels에서 표본을 모아 구한다.
	 * 보는 방향과 반사 방향을 normal과 같다고 가정한다(split-sum 근사). normal은 단위 벡터, levels는 비어 있지 않아야 한다.
	 */
	Vector3 PrefilterTexel(const std::vector<FloatCubeLevel>& levels, const Vector3& normal, float roughness)
	{
		// 셰이더의 DistributionGGX(NdotH, rough * rough)와 같은 규칙이다.
		const float alpha = roughness * roughness;
		const float alphaSquared = alpha * alpha;

		// normal을 z축으로 하는 좌표축이다. normal이 z축과 거의 같으면 보조 축을 x축으로 바꾼다.
		const Vector3 up = std::abs(normal.z) < 0.999f ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
		const Vector3 tangent = up.Cross(normal).Normalized();
		const Vector3 bitangent = normal.Cross(tangent);

		// 재료 밉 0의 텍셀 하나가 차지하는 입체각이다(구 전체 4 * Pi를 텍셀 수로 나눈 평균).
		const float baseSize = static_cast<float>(levels[0].size);
		const float texelSolidAngle = 4.0f * Math::Pi / (6.0f * baseSize * baseSize);

		Vector3 color;
		float weight = 0.0f;
		for (std::uint32_t index = 0; index < SpecularSampleCount; ++index)
		{
			const Vector3 localHalf = ImportanceSampleGGX(Hammersley(index, SpecularSampleCount), alpha);
			const Vector3 half = tangent * localHalf.x + bitangent * localHalf.y + normal * localHalf.z;
			// 보는 방향이 normal이므로 half 기준으로 normal을 반사하면 빛이 들어온 방향이다.
			const float normalDotHalf = normal.Dot(half);
			const Vector3 light = half * (2.0f * normalDotHalf) - normal;
			const float normalDotLight = normal.Dot(light);
			if (normalDotLight <= 0.0f) { continue; }

			// 이 표본이 맡는 입체각에 맞는 재료 밉을 고른다. 보는 방향 = normal이라 pdf = D / 4다.
			// + 1은 한 단계 더 흐린 밉을 읽어 밝은 점이 튀는 것을 줄이는 보정이다(Filament와 같은 값).
			const float denominator = normalDotHalf * normalDotHalf * (alphaSquared - 1.0f) + 1.0f;
			const float distribution = alphaSquared / std::max(Math::Pi * denominator * denominator, 1e-6f);
			const float pdf = std::max(distribution * 0.25f, 1e-6f);
			const float sampleSolidAngle = 1.0f / (static_cast<float>(SpecularSampleCount) * pdf);
			const float mip = 0.5f * std::log2(sampleSolidAngle / texelSolidAngle) + 1.0f;

			color += SampleCubeTrilinear(levels, light, mip) * normalDotLight;
			weight += normalDotLight;
		}

		// 표본이 모두 버려지는 경우는 없지만, 0으로 나누지 않도록 normal 방향 색을 대신 쓴다.
		if (weight <= 0.0f) { return SampleCubeTrilinear(levels, normal, 0.0f); }
		return color / weight;
	}

	/**
	 * levels(3-2 재료)로 반사 큐브를 굽는다. 결과는 RGBA16Float, 6면, 한 변 levels[0].size, 밉 최대 SpecularMipCount개다.
	 * 밉 m의 거칠기는 m / (밉 수 - 1)이다. levels는 비어 있지 않아야 하며 실패하면 outSpecular는 바꾸지 않는다.
	 */
	bool BakeSpecularCube(const std::vector<FloatCubeLevel>& levels, TexturePixelData& outSpecular)
	{
		const std::uint32_t baseSize = levels[0].size;
		const std::uint32_t mipCount = std::min(SpecularMipCount, static_cast<std::uint32_t>(levels.size()));
		// RGBA16Float는 텍셀당 8바이트다.
		constexpr std::size_t bytesPerTexel = 8;

		TexturePixelData specular;
		specular.format = TextureFormat::RGBA16Float;
		specular.width = baseSize;
		specular.height = baseSize;
		specular.mipLevels = mipCount;
		specular.faceCount = 6;
		// 면마다 밉 0부터 마지막 밉까지 이어 놓으므로 한 면의 밉 크기 합에 6을 곱한다.
		std::size_t faceBytes = 0;
		for (std::uint32_t mip = 0; mip < mipCount; ++mip)
		{
			const std::size_t size = levels[mip].size;
			faceBytes += size * size * bytesPerTexel;
		}
		specular.pixels.resize(faceBytes * 6);

		for (std::uint32_t face = 0; face < 6; ++face)
		{
			for (std::uint32_t mip = 0; mip < mipCount; ++mip)
			{
				TextureSubresourceLayout layout;
				if (!specular.GetSubresourceLayout(face, mip, layout))
				{
					Log::Write(LogLevel::Error, "EnvironmentBaker", "Failed to compute specular cube layout");
					return false;
				}

				const std::uint32_t size = layout.width;
				// 밉 0은 거칠기 0이라 한 방향만 반사하므로 재료를 그대로 옮긴다.
				const float roughness = mipCount > 1 ? static_cast<float>(mip) / static_cast<float>(mipCount - 1) : 0.0f;
				for (std::uint32_t y = 0; y < size; ++y)
				{
					for (std::uint32_t x = 0; x < size; ++x)
					{
						const Vector3 color = mip == 0
							? FetchTexel(levels[0], face, static_cast<std::int32_t>(x), static_cast<std::int32_t>(y))
							: PrefilterTexel(levels, CubemapUtility::GetTexelDirection(face, x, y, size), roughness);

						std::byte* destination = specular.pixels.data() + layout.offset + static_cast<std::size_t>(y) * layout.rowPitch + static_cast<std::size_t>(x) * bytesPerTexel;
						WriteRGBA16FloatTexel(destination, color.x, color.y, color.z);
					}
				}
			}
		}

		outSpecular = std::move(specular);
		return true;
	}

	/**
	 * levels에서 한 변이 DiffuseSize 이하인 가장 큰 밉의 모든 텍셀을 입체각 * cos로 가중 평균해 확산 큐브를 굽는다.
	 * 결과는 RGBA16Float, 6면, 그 밉과 같은 크기, 밉 1개다. levels는 비어 있지 않아야 하며 실패하면 outDiffuse는 바꾸지 않는다.
	 */
	bool BakeDiffuseCube(const std::vector<FloatCubeLevel>& levels, TexturePixelData& outDiffuse)
	{
		// levels는 크기가 줄어드는 순서라 처음 DiffuseSize 이하가 되는 밉이 그중 가장 크다. 마지막 밉은 1x1이라 항상 찾는다.
		const FloatCubeLevel* inputLevel = &levels.back();
		for (const FloatCubeLevel& level : levels)
		{
			if (level.size <= DiffuseSize)
			{
				inputLevel = &level;
				break;
			}
		}
		const std::uint32_t size = inputLevel->size;
		const std::size_t faceTexelCount = static_cast<std::size_t>(size) * size;

		// 입력 텍셀마다 방향, 색, 입체각을 미리 구해 출력 텍셀마다 다시 계산하지 않는다.
		// 번호는 face * faceTexelCount + y * size + x다. 입체각은 6면이 같아 한 면 분량만 둔다.
		std::vector<Vector3> directions(faceTexelCount * 6);
		std::vector<Vector3> colors(faceTexelCount * 6);
		std::vector<float> solidAngles(faceTexelCount);
		for (std::uint32_t y = 0; y < size; ++y)
		{
			for (std::uint32_t x = 0; x < size; ++x)
			{
				const std::size_t texel = static_cast<std::size_t>(y) * size + x;
				solidAngles[texel] = CubemapUtility::GetTexelSolidAngle(x, y, size);
				for (std::uint32_t face = 0; face < 6; ++face)
				{
					directions[face * faceTexelCount + texel] = CubemapUtility::GetTexelDirection(face, x, y, size);
					colors[face * faceTexelCount + texel] = FetchTexel(*inputLevel, face, static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
				}
			}
		}

		// RGBA16Float는 텍셀당 8바이트다.
		constexpr std::size_t bytesPerTexel = 8;
		TexturePixelData diffuse;
		diffuse.format = TextureFormat::RGBA16Float;
		diffuse.width = size;
		diffuse.height = size;
		diffuse.mipLevels = 1;
		diffuse.faceCount = 6;
		diffuse.pixels.resize(faceTexelCount * 6 * bytesPerTexel);

		for (std::uint32_t face = 0; face < 6; ++face)
		{
			TextureSubresourceLayout layout;
			if (!diffuse.GetSubresourceLayout(face, 0, layout))
			{
				Log::Write(LogLevel::Error, "EnvironmentBaker", "Failed to compute diffuse cube layout");
				return false;
			}

			for (std::uint32_t y = 0; y < size; ++y)
			{
				for (std::uint32_t x = 0; x < size; ++x)
				{
					// 출력과 입력의 크기가 같아 출력 텍셀의 방향도 표에 있다.
					const Vector3& normal = directions[face * faceTexelCount + static_cast<std::size_t>(y) * size + x];
					Vector3 color;
					float weight = 0.0f;
					for (std::size_t source = 0; source < directions.size(); ++source)
					{
						// 표면 뒤쪽 반구의 빛은 받지 않는다.
						const float cosine = normal.Dot(directions[source]);
						if (cosine <= 0.0f) { continue; }

						const float sampleWeight = solidAngles[source % faceTexelCount] * cosine;
						color += colors[source] * sampleWeight;
						weight += sampleWeight;
					}
					// 법선 쪽 반구에는 적어도 법선 텍셀 자신이 있어 weight는 0보다 크다.
					if (weight > 0.0f) { color = color / weight; }

					std::byte* destination = diffuse.pixels.data() + layout.offset + static_cast<std::size_t>(y) * layout.rowPitch + static_cast<std::size_t>(x) * bytesPerTexel;
					WriteRGBA16FloatTexel(destination, color.x, color.y, color.z);
				}
			}
		}

		outDiffuse = std::move(diffuse);
		return true;
	}
}

bool EnvironmentBaker::Bake(const TexturePixelData& source, TexturePixelData& outSpecular, TexturePixelData& outDiffuse)
{
	// 두 큐브가 같은 재료를 쓰므로 한 번만 만든다.
	std::vector<FloatCubeLevel> levels;
	if (!BuildFloatMipChain(source, SpecularBaseSize, levels)) { return false; }

	// 둘 다 성공한 뒤에만 출력에 옮겨, 하나만 실패해도 출력이 바뀌지 않게 한다.
	TexturePixelData specular;
	TexturePixelData diffuse;
	if (!BakeSpecularCube(levels, specular) || !BakeDiffuseCube(levels, diffuse)) { return false; }

	outSpecular = std::move(specular);
	outDiffuse = std::move(diffuse);
	return true;
}
