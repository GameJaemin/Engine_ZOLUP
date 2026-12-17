#include "TextureCache.h"

#include "Core/Hash.h"
#include "Core/Log.h"
#include "Image/Image.h"
#include "Image/ImageLoader.h"
#include "Paths.h"
#include "Texture/ORMImageBuilder.h"
#include "Texture/TexturePixelData.h"

#include <d3d11.h>
#include <DirectXTex.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	// 압축 결과가 달라지는 변경(형식, 품질, 밉 필터, ORM 합성 규칙)을 하면 올린다. 옛 캐시는 폴더가 달라 쓰이지 않는다.
	constexpr std::string_view CacheVersion = "v1";
	// 블록 압축 형식에서 4x4 블록 하나의 바이트 수다(BC7).
	constexpr std::size_t BytesPerBlock = 16;

	std::string ToUtf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.generic_u8string();
		return std::string(text.begin(), text.end());
	}

	/** 이 버전 캐시 파일이 놓이는 폴더의 절대 경로다. */
	bool GetCacheDirectory(std::filesystem::path& outPath)
	{
		std::filesystem::path rootPath;
		if (!Paths::GetRootDirectory(rootPath))
		{
			Log::Write(LogLevel::Error, "TextureCache", "Failed to find root directory");
			return false;
		}
		outPath = rootPath / "DerivedDataCache" / "Textures" / CacheVersion;
		return true;
	}

	/** 같은 파일의 다른 표기(./, .., 구분자)가 같은 기록을 쓰도록 상대 경로를 정규화한다. */
	std::string MakePathKey(std::string_view relativePath)
	{
		const std::filesystem::path path(std::u8string(relativePath.begin(), relativePath.end()));
		return ToUtf8(path.lexically_normal());
	}

	std::string ToHex(const TextureSourceHash& hash)
	{
		std::string text;
		text.reserve(hash.size() * 2);
		for (const std::uint8_t value : hash) { std::format_to(std::back_inserter(text), "{:02x}", value); }
		return text;
	}

	bool ParseHex(std::string_view text, TextureSourceHash& outHash)
	{
		if (text.size() != outHash.size() * 2) { return false; }
		TextureSourceHash hash{};
		for (std::size_t i = 0; i < hash.size(); ++i)
		{
			const char* begin = text.data() + i * 2;
			if (std::from_chars(begin, begin + 2, hash[i], 16).ptr != begin + 2) { return false; }
		}
		outHash = hash;
		return true;
	}

	template <typename Number>
	bool ParseNumber(std::string_view text, Number& outValue)
	{
		const char* end = text.data() + text.size();
		return !text.empty() && std::from_chars(text.data(), end, outValue).ptr == end;
	}

	/** 파일 내용 전체를 SHA-256으로 해시한다. 실패하면 로그를 남긴다. */
	bool HashFileContent(const std::filesystem::path& absolutePath, std::string_view relativePath, TextureSourceHash& outHash)
	{
		std::ifstream file(absolutePath, std::ios::binary | std::ios::ate);
		const std::streamoff size = file ? static_cast<std::streamoff>(file.tellg()) : -1;
		if (size < 0)
		{
			Log::Write(LogLevel::Error, "TextureCache", "Failed to open source: " + std::string(relativePath));
			return false;
		}

		std::vector<std::byte> bytes(static_cast<std::size_t>(size));
		file.seekg(0);
		if (!file.read(reinterpret_cast<char*>(bytes.data()), size) || !HashSHA256(bytes, outHash))
		{
			Log::Write(LogLevel::Error, "TextureCache", "Failed to hash source: " + std::string(relativePath));
			return false;
		}
		return true;
	}

	std::string_view GetKindSuffix(TextureCacheKind kind)
	{
		switch (kind)
		{
		case TextureCacheKind::SRGB: return "srgb";
		case TextureCacheKind::Linear: return "linear";
		case TextureCacheKind::ORM: return "orm";
		}
		return "unknown";
	}

	bool LoadImageAt(std::string_view relativePath, Image& outImage)
	{
		std::filesystem::path absolutePath;
		return Paths::GetAbsolutePath(relativePath, absolutePath) && ImageLoader::LoadImageFile(absolutePath, outImage);
	}

	/** 원본을 런타임과 같은 방법(ImageLoader, ORMImageBuilder)으로 RGBA8 이미지로 읽는다. 실패 이유는 각 함수가 남긴다. */
	bool LoadSourceImage(const TextureCacheSource& source, Image& outImage)
	{
		if (source.kind != TextureCacheKind::ORM) { return LoadImageAt(source.path, outImage); }

		Image occlusion;
		Image metallicRoughness;
		if (!source.path.empty() && !LoadImageAt(source.path, occlusion)) { return false; }
		// 두 입력이 같은 파일이면 AssetManager::LoadORMTexture처럼 한 번만 읽어 함께 쓴다.
		const bool isSameImage = !source.path.empty() && source.path == source.secondPath;
		if (!source.secondPath.empty() && !isSameImage && !LoadImageAt(source.secondPath, metallicRoughness)) { return false; }

		const Image* occlusionImage = source.path.empty() ? nullptr : &occlusion;
		const Image* metallicRoughnessImage = isSameImage ? &occlusion : (source.secondPath.empty() ? nullptr : &metallicRoughness);
		return ORMImageBuilder::Create(occlusionImage, metallicRoughnessImage, outImage);
	}

	void LogFailure(const TextureCacheSource& source, std::string_view step, HRESULT result)
	{
		Log::Write(LogLevel::Error, "TextureCache", std::format("{} failed for '{}' '{}', HRESULT 0x{:08X}", step, source.path, source.secondPath, static_cast<std::uint32_t>(result)));
	}
}

bool TextureSourceHashes::GetHash(std::string_view relativePath, TextureSourceHash& outHash)
{
	if (relativePath.empty())
	{
		outHash = {};
		return true;
	}

	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "TextureCache", "Failed to resolve source path: " + std::string(relativePath));
		return false;
	}

	std::error_code error;
	Entry entry;
	entry.size = std::filesystem::file_size(absolutePath, error);
	if (!error) { entry.modifiedTime = static_cast<std::int64_t>(std::filesystem::last_write_time(absolutePath, error).time_since_epoch().count()); }
	if (error)
	{
		Log::Write(LogLevel::Error, "TextureCache", std::format("Failed to read source file information '{}': {}", relativePath, error.message()));
		return false;
	}

	if (!isLoaded) { LoadRecord(); }

	const std::string pathKey = MakePathKey(relativePath);
	const auto found = entries.find(pathKey);
	if (found != entries.end() && found->second.size == entry.size && found->second.modifiedTime == entry.modifiedTime)
	{
		outHash = found->second.hash;
		return true;
	}

	if (!HashFileContent(absolutePath, relativePath, entry.hash)) { return false; }
	entries.insert_or_assign(pathKey, entry);
	AppendRecord(pathKey, entry);
	outHash = entry.hash;
	return true;
}

void TextureSourceHashes::LoadRecord()
{
	isLoaded = true;

	std::filesystem::path directory;
	if (!GetCacheDirectory(directory)) { return; }

	// 기록이 없으면 빈 상태로 시작한다. 같은 경로가 여러 줄이면 마지막 줄이 이긴다.
	std::ifstream file(directory / "SourceHashes", std::ios::binary);
	std::string line;
	while (std::getline(file, line))
	{
		// 줄 형식: 해시 64자, 크기, 수정 시각 틱, 경로를 탭으로 나눈다. 경로는 마지막이라 탭이 있어도 그대로 둔다.
		std::array<std::string_view, 4> fields;
		std::string_view rest = line;
		bool isComplete = true;
		for (std::size_t i = 0; i < 3; ++i)
		{
			const std::size_t tab = rest.find('\t');
			if (tab == std::string_view::npos) { isComplete = false; break; }
			fields[i] = rest.substr(0, tab);
			rest.remove_prefix(tab + 1);
		}
		fields[3] = rest;

		// 다른 에디터와 동시에 쓰다 섞인 줄처럼 읽을 수 없는 줄은 건너뛴다. 그 파일은 다음에 다시 해시한다.
		Entry entry;
		if (!isComplete || fields[3].empty() || !ParseHex(fields[0], entry.hash) || !ParseNumber(fields[1], entry.size) || !ParseNumber(fields[2], entry.modifiedTime)) { continue; }
		entries.insert_or_assign(std::string(fields[3]), entry);
	}
}

void TextureSourceHashes::AppendRecord(const std::string& pathKey, const Entry& entry)
{
	std::filesystem::path directory;
	if (!GetCacheDirectory(directory)) { return; }

	// 기록은 해시 계산을 건너뛰는 보조 자료라 쓰지 못해도 결과는 같다. 경고만 남긴다.
	std::error_code error;
	std::filesystem::create_directories(directory, error);
	std::ofstream file(directory / "SourceHashes", std::ios::binary | std::ios::app);
	if (error || !(file << std::format("{}\t{}\t{}\t{}\n", ToHex(entry.hash), entry.size, entry.modifiedTime, pathKey)))
	{
		Log::Write(LogLevel::Warning, "TextureCache", "Failed to append source hash record: " + pathKey);
	}
}

bool TextureCache::GetCachePath(const TextureCacheSource& source, TextureSourceHashes& hashes, std::filesystem::path& outPath)
{
	TextureSourceHash hash;
	if (!hashes.GetHash(source.path, hash)) { return false; }

	if (source.kind == TextureCacheKind::ORM)
	{
		// 두 원본의 해시를 이어 한 번 더 해시해 이름을 64글자로 유지한다.
		TextureSourceHash secondHash;
		if (!hashes.GetHash(source.secondPath, secondHash)) { return false; }

		std::array<std::byte, 64> joined;
		std::transform(hash.begin(), hash.end(), joined.begin(), [](std::uint8_t value) { return std::byte{ value }; });
		std::transform(secondHash.begin(), secondHash.end(), joined.begin() + 32, [](std::uint8_t value) { return std::byte{ value }; });
		if (!HashSHA256(joined, hash))
		{
			Log::Write(LogLevel::Error, "TextureCache", std::format("Failed to hash ORM sources '{}' '{}'", source.path, source.secondPath));
			return false;
		}
	}

	std::filesystem::path directory;
	if (!GetCacheDirectory(directory)) { return false; }

	outPath = directory / std::format("{}.{}.dds", ToHex(hash), GetKindSuffix(source.kind));
	return true;
}

bool TextureCache::Load(const std::filesystem::path& cachePath, TextureCacheKind kind, TexturePixelData& outData)
{
	std::error_code error;
	if (!std::filesystem::is_regular_file(cachePath, error)) { return false; }

	const std::string cacheName = ToUtf8(cachePath.filename());
	DirectX::TexMetadata metadata;
	DirectX::ScratchImage scratch;
	const HRESULT result = DirectX::LoadFromDDSFile(cachePath.c_str(), DirectX::DDS_FLAGS_NONE, &metadata, scratch);
	if (FAILED(result))
	{
		Log::Write(LogLevel::Error, "TextureCache", std::format("Failed to read cache file {}, HRESULT 0x{:08X}", cacheName, static_cast<std::uint32_t>(result)));
		return false;
	}

	const bool isSRGB = kind == TextureCacheKind::SRGB;
	const DXGI_FORMAT expectedFormat = isSRGB ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
	// Windows 헤더의 max 매크로를 피하려고 괄호로 감싼다.
	constexpr std::size_t MaxSize = (std::numeric_limits<std::uint32_t>::max)();
	if (metadata.dimension != DirectX::TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 || metadata.depth != 1 || metadata.IsCubemap()
		|| metadata.format != expectedFormat || metadata.width > MaxSize || metadata.height > MaxSize || metadata.mipLevels > MaxSize)
	{
		Log::Write(LogLevel::Error, "TextureCache", "Unexpected cache file layout or format: " + cacheName);
		return false;
	}

	TexturePixelData data;
	data.format = isSRGB ? TextureFormat::BC7SRGB : TextureFormat::BC7UNorm;
	data.width = static_cast<std::uint32_t>(metadata.width);
	data.height = static_cast<std::uint32_t>(metadata.height);
	data.mipLevels = static_cast<std::uint32_t>(metadata.mipLevels);
	data.faceCount = 1;

	// GetSubresourceLayout은 전체 크기가 맞아야 쓸 수 있으므로, 우리 배치(밉 순서, 행 사이 여백 없음)의 크기를 먼저 정한다.
	std::size_t totalSize = 0;
	for (std::uint32_t mip = 0; mip < data.mipLevels; ++mip)
	{
		const std::size_t mipWidth = (std::max<std::size_t>)(1, metadata.width >> mip);
		const std::size_t mipHeight = (std::max<std::size_t>)(1, metadata.height >> mip);
		totalSize += ((mipWidth + 3) / 4) * ((mipHeight + 3) / 4) * BytesPerBlock;
	}
	data.pixels.resize(totalSize);

	// DirectXTex의 메모리 배치에 기대지 않고, 밉마다 우리 배치 위치에 블록 행 단위로 옮긴다.
	for (std::uint32_t mip = 0; mip < data.mipLevels; ++mip)
	{
		TextureSubresourceLayout layout;
		const DirectX::Image* image = scratch.GetImage(mip, 0, 0);
		if (!data.GetSubresourceLayout(0, mip, layout) || image == nullptr || image->rowPitch < layout.rowPitch
			|| image->slicePitch < image->rowPitch * (layout.size / layout.rowPitch))
		{
			Log::Write(LogLevel::Error, "TextureCache", std::format("Cache file mip {} does not match the expected layout: {}", mip, cacheName));
			return false;
		}

		const std::size_t rowCount = layout.size / layout.rowPitch;
		for (std::size_t row = 0; row < rowCount; ++row)
		{
			std::memcpy(data.pixels.data() + layout.offset + row * layout.rowPitch, image->pixels + row * image->rowPitch, layout.rowPitch);
		}
	}

	outData = std::move(data);
	return true;
}

TextureCacheBuilder::TextureCacheBuilder(TextureSourceHashes& inHashes)
	: hashes(inHashes)
{
	// BC7 GPU 압축은 컴퓨트 셰이더를 쓰므로 기능 수준 11_0을 요구한다. 렌더러의 D3D12 장치와는 별개다.
	const D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
	const HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &featureLevel, 1, D3D11_SDK_VERSION, &device, nullptr, nullptr);
	if (FAILED(result))
	{
		device = nullptr;
		Log::Write(LogLevel::Warning, "TextureCache", std::format("Failed to create D3D11 device, compressing on CPU, HRESULT 0x{:08X}", static_cast<std::uint32_t>(result)));
		return;
	}
	Log::Write(LogLevel::Info, "TextureCache", "Compressing on GPU");
}

TextureCacheBuilder::~TextureCacheBuilder()
{
	if (device != nullptr) { device->Release(); }
}

TextureCacheBuildResult TextureCacheBuilder::Build(const TextureCacheSource& source)
{
	std::filesystem::path cachePath;
	if (!TextureCache::GetCachePath(source, hashes, cachePath)) { return TextureCacheBuildResult::Failed; }

	std::error_code error;
	if (std::filesystem::is_regular_file(cachePath, error)) { return TextureCacheBuildResult::AlreadyCached; }

	Image image;
	if (!LoadSourceImage(source, image))
	{
		Log::Write(LogLevel::Error, "TextureCache", std::format("Failed to load source '{}' '{}'", source.path, source.secondPath));
		return TextureCacheBuildResult::Failed;
	}

	// 블록 압축 텍스처는 밉 0의 가로와 세로가 4의 배수여야 한다(TexturePixelData::IsValid).
	if (image.width % 4 != 0 || image.height % 4 != 0)
	{
		Log::Write(LogLevel::Info, "TextureCache", std::format("Skipped '{}' '{}': size {}x{} is not a multiple of 4", source.path, source.secondPath, image.width, image.height));
		return TextureCacheBuildResult::Skipped;
	}

	const bool isSRGB = source.kind == TextureCacheKind::SRGB;
	DirectX::Image sourceImage{};
	sourceImage.width = image.width;
	sourceImage.height = image.height;
	sourceImage.format = isSRGB ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
	sourceImage.rowPitch = static_cast<std::size_t>(image.width) * 4;
	sourceImage.slicePitch = sourceImage.rowPitch * image.height;
	sourceImage.pixels = reinterpret_cast<std::uint8_t*>(image.pixels.data());

	// WIC 필터는 COM 초기화가 필요하고 감마를 고려하지 않으므로 DirectXTex 자체 필터를 쓴다.
	// 색 텍스처는 선형 값으로 바꿔 평균을 낸다. 노멀은 평균만 내고 길이를 다시 1로 맞추지 않는다.
	DirectX::TEX_FILTER_FLAGS filter = DirectX::TEX_FILTER_DEFAULT | DirectX::TEX_FILTER_FORCE_NON_WIC;
	if (isSRGB) { filter |= DirectX::TEX_FILTER_SRGB; }

	DirectX::ScratchImage mipChain;
	HRESULT result = DirectX::GenerateMipMaps(sourceImage, filter, 0, mipChain);
	if (FAILED(result))
	{
		LogFailure(source, "GenerateMipMaps", result);
		return TextureCacheBuildResult::Failed;
	}

	DirectX::ScratchImage compressed;
	const DXGI_FORMAT compressedFormat = isSRGB ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
	if (device != nullptr)
	{
		// alphaWeight 1.0은 알파 오차를 색 오차와 같은 무게로 본다(DirectXTex 문서의 일반 값).
		result = DirectX::Compress(device, mipChain.GetImages(), mipChain.GetImageCount(), mipChain.GetMetadata(), compressedFormat, DirectX::TEX_COMPRESS_DEFAULT, 1.0f, compressed);
	}
	else
	{
		result = DirectX::Compress(mipChain.GetImages(), mipChain.GetImageCount(), mipChain.GetMetadata(), compressedFormat, DirectX::TEX_COMPRESS_PARALLEL, DirectX::TEX_THRESHOLD_DEFAULT, compressed);
	}
	if (FAILED(result))
	{
		LogFailure(source, "Compress", result);
		return TextureCacheBuildResult::Failed;
	}

	std::filesystem::create_directories(cachePath.parent_path(), error);
	if (error)
	{
		Log::Write(LogLevel::Error, "TextureCache", "Failed to create cache directory: " + error.message());
		return TextureCacheBuildResult::Failed;
	}

	// 임시 파일에 다 쓴 뒤 이름을 바꿔, 중간에 멈춰도 반쯤 쓴 파일이 캐시 이름으로 남지 않게 한다.
	std::filesystem::path temporaryPath = cachePath;
	temporaryPath += ".tmp";
	result = DirectX::SaveToDDSFile(compressed.GetImages(), compressed.GetImageCount(), compressed.GetMetadata(), DirectX::DDS_FLAGS_NONE, temporaryPath.c_str());
	if (FAILED(result))
	{
		LogFailure(source, "SaveToDDSFile", result);
		std::filesystem::remove(temporaryPath, error);
		return TextureCacheBuildResult::Failed;
	}

	std::filesystem::rename(temporaryPath, cachePath, error);
	if (error)
	{
		Log::Write(LogLevel::Error, "TextureCache", "Failed to rename cache file: " + error.message());
		std::filesystem::remove(temporaryPath, error);
		return TextureCacheBuildResult::Failed;
	}

	const std::u8string cacheName = cachePath.filename().u8string();
	Log::Write(LogLevel::Info, "TextureCache", std::format("Built '{}' '{}' -> {}", source.path, source.secondPath, std::string(cacheName.begin(), cacheName.end())));
	return TextureCacheBuildResult::Built;
}
