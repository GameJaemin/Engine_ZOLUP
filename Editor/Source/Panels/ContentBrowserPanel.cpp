#include "ContentBrowserPanel.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "DataHub_Interface.h"
#include "EditorAssetDragDrop.h"
#include "Image/Image.h"
#include "Image/ImageLoader.h"
#include "Paths.h"
#include "Renderer/MaterialFile.h"
#include "Renderer/ParticleEffectFile.h"
#include "Scene/LevelFile.h"
#include "UI/WidgetTree.h"
#include "UI/WidgetTreeFile.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	constexpr std::uint32_t ThumbnailMaxEdge = 96;
	constexpr int ThumbnailLoadsPerFrame = 2;
	constexpr std::size_t BytesPerPixel = 4;

	/** UTF-8 이름을 두 줄까지 그리고, 둘째 줄을 넘기면 그 줄에 말줄임표를 붙인다. */
	void DrawTileName(ImDrawList& drawList, ImVec2 position, float tileWidth, float padding, std::string_view name)
	{
		ImFont* font = ImGui::GetFont();
		const float fontSize = ImGui::GetFontSize();
		const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
		constexpr char Ellipsis[] = "...";
		const float ellipsisWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, Ellipsis).x;
		const char* const nameEnd = name.data() + name.size();
		float width = tileWidth - padding * 2.0f;
		const char* firstLineEnd = font->CalcWordWrapPosition(fontSize, name.data(), nameEnd, width);
		// ImGui는 너비가 부족해도 첫 글자 하나를 반환할 수 있다.
		const float firstLineWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.data(), firstLineEnd).x;
		const float minimumWidth = (std::max)(firstLineWidth, ellipsisWidth);
		if (width < minimumWidth)
		{
			width = (std::min)(minimumWidth, tileWidth);
			firstLineEnd = font->CalcWordWrapPosition(fontSize, name.data(), nameEnd, width);
		}
		position.x += (tileWidth - width) * 0.5f;

		const char* lastLine = name.data();
		if (firstLineWidth <= width)
		{
			drawList.AddText(font, fontSize, position, color, name.data(), firstLineEnd);
			lastLine = firstLineEnd;
			while (lastLine < nameEnd && ImCharIsBlankA(*lastLine)) { ++lastLine; }
			if (lastLine == nameEnd) { return; }

			position.y += fontSize;
			if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, lastLine, nameEnd).x <= width)
			{
				drawList.AddText(font, fontSize, position, color, lastLine, nameEnd);
				return;
			}
		}

		if (ellipsisWidth > width)
		{
			const char* ellipsisEnd = Ellipsis;
			font->CalcTextSizeA(fontSize, width, 0.0f, Ellipsis, nullptr, &ellipsisEnd);
			drawList.AddText(font, fontSize, position, color, Ellipsis, ellipsisEnd);
			return;
		}

		const char* lastLineEnd = lastLine;
		// 글자 폭을 재면서 UTF-8 문자 경계에서 멈춘다.
		font->CalcTextSizeA(fontSize, width - ellipsisWidth, 0.0f, lastLine, nameEnd, &lastLineEnd);
		while (lastLineEnd > lastLine && ImCharIsBlankA(lastLineEnd[-1])) { --lastLineEnd; }

		std::string shortenedName(lastLine, lastLineEnd);
		shortenedName += Ellipsis;
		drawList.AddText(font, fontSize, position, color, shortenedName.c_str());
	}

	// ###뒤만 ID로 쓰므로 제목이 바뀌어도 같은 창이다.
	constexpr const char* CreateFolderPopupTitle = "새 폴더###ContentCreate";
	constexpr const char* CreateMapPopupTitle = "새 맵###ContentCreate";
	constexpr const char* CreateMaterialPopupTitle = "새 재질###ContentCreate";
	constexpr const char* CreateParticleEffectPopupTitle = "새 파티클 효과###ContentCreate";
	constexpr const char* CreateWidgetPopupTitle = "새 위젯###ContentCreate";
	constexpr const char* ImportPopupTitle = "파일을 덮어쓰시겠습니까?###ContentImport";
	constexpr const char* DeletePopupTitle = "삭제하시겠습니까?###ContentDelete";
	constexpr const char* RenamePopupTitle = "이름 바꾸기###ContentRename";
	constexpr const char* MovePopupTitle = "옮기시겠습니까?###ContentMove";

	// 한 줄에 "폴더 키=RRGGBB" 하나씩 적는 개인 설정 파일이다.
	constexpr const char* FolderColorsPath = "Saved/Editor/ContentBrowserFolderColors.txt";

	/** 폴더 경로를 folderColors와 트리 선택 비교에 쓰는 키로 바꾼다. MakeAssetKey 결과에서 끝의 /를 뺀다. */
	std::string MakeFolderKey(std::string_view path)
	{
		std::string key = Paths::MakeAssetKey(path);
		if (!key.empty() && key.back() == '/')
		{
			key.pop_back();
		}

		return key;
	}

	/** 경로의 폴더 구간 중 Maps가 있으면 true를 반환한다. 맵 분류와 New Map 메뉴가 같은 규칙을 쓴다. */
	bool HasMapsFolder(const std::filesystem::path& directory)
	{
		for (const std::filesystem::path& part : directory)
		{
			if (CompareStringOrdinal(part.c_str(), -1, L"Maps", -1, TRUE) == CSTR_EQUAL) { return true; }
		}

		return false;
	}

	/** 경로를 로그에 쓸 UTF-8 문자열로 바꾼다. */
	std::string ToUtf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}

	/**
	 * directory가 source와 같은 폴더에 있거나(source가 이미 그 폴더의 항목), source 안에 있으면 true다.
	 * 경로를 확인하지 못하면 outError에 이유를 담고 false를 반환한다.
	 */
	bool IsSameOrInside(const std::filesystem::path& directory, const std::filesystem::path& source, std::error_code& outError)
	{
		// 대소문자와 . 또는 .. 구간이 달라도 같은 위치면 같은 경로가 되도록 실제 디스크 기준으로 맞춘다.
		const std::filesystem::path canonicalDirectory = std::filesystem::canonical(directory, outError);
		if (outError) { return false; }

		const std::filesystem::path canonicalSource = std::filesystem::canonical(source, outError);
		if (outError) { return false; }

		if (canonicalSource.parent_path() == canonicalDirectory) { return true; }

		// directory가 source와 같거나 그 안에 있으면 source 기준 상대 경로가 ..으로 시작하지 않는다.
		const std::filesystem::path relative = canonicalDirectory.lexically_relative(canonicalSource);
		return !relative.empty() && *relative.begin() != "..";
	}

	/** 새 항목의 디스크 이름이다. 맵은 Level 파일, 재질은 재질 파일, 파티클 효과는 파티클 파일, 위젯은 UI 파일 확장자를 붙인다. */
	std::string MakeCreateFileName(ContentBrowserCreateKind kind, std::string_view name)
	{
		std::string fileName(name);
		if (kind == ContentBrowserCreateKind::Map)
		{
			fileName += ".json";
		}
		else if (kind == ContentBrowserCreateKind::Material)
		{
			fileName += ".material.json";
		}
		else if (kind == ContentBrowserCreateKind::ParticleEffect)
		{
			fileName += ".particle.json";
		}
		else if (kind == ContentBrowserCreateKind::Widget)
		{
			fileName += ".widget.json";
		}

		return fileName;
	}

	/** 새 항목 이름 창의 제목이다. 모든 창이 같은 ID를 써서 한 번에 하나만 열린다. */
	const char* GetCreatePopupTitle(ContentBrowserCreateKind kind)
	{
		switch (kind)
		{
		case ContentBrowserCreateKind::Map: return CreateMapPopupTitle;
		case ContentBrowserCreateKind::Material: return CreateMaterialPopupTitle;
		case ContentBrowserCreateKind::ParticleEffect: return CreateParticleEffectPopupTitle;
		case ContentBrowserCreateKind::Widget: return CreateWidgetPopupTitle;
		default: return CreateFolderPopupTitle;
		}
	}

	/** 새 항목 이름 창에 처음 채우는 이름이다. */
	std::string_view GetCreateDefaultName(ContentBrowserCreateKind kind)
	{
		switch (kind)
		{
		case ContentBrowserCreateKind::Map: return "NewMap";
		case ContentBrowserCreateKind::Material: return "NewMaterial";
		case ContentBrowserCreateKind::ParticleEffect: return "NewParticleEffect";
		case ContentBrowserCreateKind::Widget: return "NewWidget";
		default: return "NewFolder";
		}
	}

	Image CreateThumbnailImage(Image&& source)
	{
		const std::uint32_t longestEdge = (std::max)(source.width, source.height);
		if (longestEdge <= ThumbnailMaxEdge) { return std::move(source); }

		Image thumbnail;
		const std::uint32_t scaledWidth = static_cast<std::uint32_t>(static_cast<std::uint64_t>(source.width) * ThumbnailMaxEdge / longestEdge);
		const std::uint32_t scaledHeight = static_cast<std::uint32_t>(static_cast<std::uint64_t>(source.height) * ThumbnailMaxEdge / longestEdge);
		thumbnail.width = (std::max)(1u, scaledWidth);
		thumbnail.height = (std::max)(1u, scaledHeight);
		thumbnail.pixels.resize(static_cast<std::size_t>(thumbnail.width) * thumbnail.height * BytesPerPixel);

		// 축소된 픽셀의 중심에 대응하는 원본 픽셀 하나를 복사한다.
		for (std::uint32_t y = 0; y < thumbnail.height; ++y)
		{
			const std::size_t sourceY = static_cast<std::uint64_t>(2 * y + 1) * source.height / (2 * thumbnail.height);
			for (std::uint32_t x = 0; x < thumbnail.width; ++x)
			{
				const std::size_t sourceX = static_cast<std::uint64_t>(2 * x + 1) * source.width / (2 * thumbnail.width);
				const std::size_t sourceOffset = (sourceY * source.width + sourceX) * BytesPerPixel;
				const std::size_t destinationOffset = (static_cast<std::size_t>(y) * thumbnail.width + x) * BytesPerPixel;
				std::copy_n(source.pixels.data() + sourceOffset, BytesPerPixel, thumbnail.pixels.data() + destinationOffset);
			}
		}

		return thumbnail;
	}

	/** 호출자는 빈 경로와 절대 경로를 거부하고 lexically_normal로 정규화한 상대 경로를 전달한다. */
	bool IsContentRelativePath(const std::filesystem::path& relativePath)
	{
		auto part = relativePath.begin();

		const bool isGame = CompareStringOrdinal(part->c_str(), -1, L"Game", -1, TRUE) == CSTR_EQUAL;
		const bool isEngine = CompareStringOrdinal(part->c_str(), -1, L"Engine", -1, TRUE) == CSTR_EQUAL;

		if (!isGame && !isEngine) { return false; }

		++part;
		if (part == relativePath.end()) { return false; }

		const bool isContent = CompareStringOrdinal(part->c_str(), -1, L"Content", -1, TRUE) == CSTR_EQUAL;
		if (!isContent) { return false; }

		return true;
	}

	/**
	 * root는 실제 경로로 정규화한 저장소 루트다.
	 * relativePath는 정규화와 Content 상대 경로 검사를 통과한 경로다.
	 * outError는 오류가 없는 상태로 전달한다. 실패 시 오류를 기록한다.
	 */
	bool CheckNoReparsePoints(const std::filesystem::path& root, const std::filesystem::path& relativePath, std::error_code& outError)
	{
		std::filesystem::path currentPath = root;

		for (const std::filesystem::path& part : relativePath)
		{
			currentPath /= part;

			const DWORD attributes = GetFileAttributesW(currentPath.c_str());

			if (attributes == INVALID_FILE_ATTRIBUTES)
			{
				const DWORD error = GetLastError();
				outError = std::error_code(static_cast<int>(error), std::system_category());
				return false;
			}

			if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
			{
				outError = std::make_error_code(std::errc::permission_denied);
				return false;
			}
		}

		return true;
	}

	/**
	 * root와 directory는 canonical로 구한 절대 경로다.
	 * directory가 저장소의 두 Content 루트 중 하나에 속하는지 확인한다.
	 */
	bool IsInsideContentRoot(const std::filesystem::path& root, const std::filesystem::path& directory)
	{
		auto rootPart = root.begin();
		auto directoryPart = directory.begin();

		while (rootPart != root.end())
		{
			if (directoryPart == directory.end()) { return false; }

			const bool isEqual = CompareStringOrdinal(rootPart->c_str(), -1, directoryPart->c_str(), -1, TRUE) == CSTR_EQUAL;
			if (!isEqual) { return false; }

			++rootPart;
			++directoryPart;
		}

		if (directoryPart == directory.end()) { return false; }

		std::filesystem::path relativePath;
		while (directoryPart != directory.end())
		{
			relativePath /= *directoryPart;
			++directoryPart;
		}

		return IsContentRelativePath(relativePath);
	}

	/**
	 * 일반 파일의 저장소 기준 상대 경로를 받아 표시용 유형을 반환한다.
	 * 파일을 열거나 에셋을 로딩하지 않는다.
	 */
	ContentBrowserEntryType ClassifyFile(const std::filesystem::path& relativePath)
	{
		const std::u8string filenameUtf8 = relativePath.filename().generic_u8string();
		const std::string filename(filenameUtf8.begin(), filenameUtf8.end());
		const std::string key = Paths::MakeAssetKey(filename);

		if (key.ends_with(".prefab.json")) { return ContentBrowserEntryType::Prefab; }
		if (key.ends_with(".gltf")) { return ContentBrowserEntryType::Model; }
		// Maps 폴더 안에서 만든 재질, 파티클, UI 파일을 맵으로 분류하지 않도록 맵 검사보다 먼저 본다.
		if (key.ends_with(".widget.json")) { return ContentBrowserEntryType::Widget; }
		if (key.ends_with(".material.json")) { return ContentBrowserEntryType::Material; }
		if (key.ends_with(".particle.json")) { return ContentBrowserEntryType::ParticleEffect; }

		if (key.ends_with(".json") && HasMapsFolder(relativePath.parent_path()))
		{
			return ContentBrowserEntryType::Map;
		}

		if (key.ends_with(".png") || key.ends_with(".jpg") || key.ends_with(".jpeg"))
		{
			return ContentBrowserEntryType::Image;
		}

		if (key.ends_with(".bin")) { return ContentBrowserEntryType::Binary; }

		return ContentBrowserEntryType::File;
	}

	/**
	 * 파일 이름에서 이름 바꾸기가 유지할 확장자 부분을 반환한다. 반환값은 fileName의 뒷부분을 가리킨다.
	 * .prefab.json, .material.json, .particle.json, .widget.json, .spriteatlas.json, .sequence.json, .level.json은 통째로, 그 밖에는 마지막 점부터다. 점이 없거나 맨 앞에만 있으면 빈 문자열이다.
	 */
	std::string_view GetFixedExtension(std::string_view fileName)
	{
		const std::string key = Paths::MakeAssetKey(fileName);
		for (const std::string_view suffix : { std::string_view(".prefab.json"), std::string_view(".material.json"), std::string_view(".particle.json"), std::string_view(".widget.json"), std::string_view(".spriteatlas.json"), std::string_view(".sequence.json"), std::string_view(".level.json") })
		{
			// 접미사만 있는 이름은 이름 부분이 비게 되므로 겹 확장자로 보지 않는다.
			if (key.size() > suffix.size() && key.ends_with(suffix)) { return fileName.substr(fileName.size() - suffix.size()); }
		}

		const std::size_t dot = fileName.rfind('.');
		if (dot == std::string_view::npos || dot == 0) { return {}; }

		return fileName.substr(dot);
	}

	/**
	 * left를 right보다 앞에 배치해야 하면 true를 반환한다.
	 * 폴더를 먼저 배치하고, 같은 종류끼리는 ASCII 대소문자를 무시한 이름순으로 비교한다.
	 */
	bool IsEntryLess(const ContentBrowserEntry& left, const ContentBrowserEntry& right)
	{
		const bool isLeftFolder = left.type == ContentBrowserEntryType::Folder;
		const bool isRightFolder = right.type == ContentBrowserEntryType::Folder;

		// 한쪽만 폴더이면 이름과 관계없이 폴더를 앞에 배치한다.
		if (isLeftFolder != isRightFolder)
		{
			return isLeftFolder;
		}

		// 표시할 원본 이름은 유지하고, 비교용 키에만 소문자 변환을 적용한다.
		const std::string leftKey = Paths::MakeAssetKey(left.name);
		const std::string rightKey = Paths::MakeAssetKey(right.name);

		if (leftKey != rightKey)
		{
			return leftKey < rightKey;
		}

		// 대소문자만 다른 이름도 순서가 일정하도록 원본 이름으로 비교한다.
		return left.name < right.name;
	}

	/**
	 * 콘텐츠 항목의 표시용 유형 이름을 반환한다.
	 * 반환 문자열은 문자열 리터럴이며, 호출자가 해제하거나 수정하지 않는다.
	 */
	const char* GetEntryTypeLabel(ContentBrowserEntryType type)
	{
		switch (type)
		{
		case ContentBrowserEntryType::Folder:
			return "Folder";

		case ContentBrowserEntryType::Model:
			return "Model";

		case ContentBrowserEntryType::Prefab:
			return "Prefab";

		case ContentBrowserEntryType::Map:
			return "Map";

		case ContentBrowserEntryType::Widget:
			return "Widget";

		case ContentBrowserEntryType::Material:
			return "Material";

		case ContentBrowserEntryType::ParticleEffect:
			return "Particle Effect";

		case ContentBrowserEntryType::Image:
			return "Image";

		case ContentBrowserEntryType::Binary:
			return "Binary";

		case ContentBrowserEntryType::File:
			return "File";
		}

		// 알 수 없는 유형도 일반 파일로 표시한다.
		return "File";
	}

	/**
	 * 콘텐츠 항목의 유형 아이콘 글자(UTF-8)를 반환한다.
	 * Font Awesome이 기본 폰트에 합쳐져 있어야 보인다. 반환 문자열은 문자열 리터럴이다.
	 */
	const char* GetEntryTypeIcon(ContentBrowserEntryType type)
	{
		switch (type)
		{
		case ContentBrowserEntryType::Folder: return "\xEF\x81\xBB"; // U+F07B folder
		case ContentBrowserEntryType::Model: return "\xEF\x86\xB2";  // U+F1B2 cube
		case ContentBrowserEntryType::Prefab: return "\xEF\x86\xB3"; // U+F1B3 cubes
		case ContentBrowserEntryType::Map: return "\xEF\x89\xB9";    // U+F279 map
		case ContentBrowserEntryType::Widget: return "\xEF\x8B\x90"; // U+F2D0 window-maximize
		case ContentBrowserEntryType::Material: return "\xEF\x94\xBF"; // U+F53F palette
		case ContentBrowserEntryType::ParticleEffect: return "\xEF\x81\xAD"; // U+F06D fire
		case ContentBrowserEntryType::Image: return "\xEF\x80\xBE";  // U+F03E image
		case ContentBrowserEntryType::Binary: return "\xEF\x87\x86"; // U+F1C6 file-zipper
		case ContentBrowserEntryType::File: return "\xEF\x85\x9B";   // U+F15B file
		}

		// 알 수 없는 유형도 일반 파일로 표시한다.
		return "\xEF\x85\x9B";
	}
}

bool ContentBrowserPanel::Initialize()
{
	std::filesystem::path directory;
	if (!Paths::GetRootDirectory(directory)) { return false; }

	// 루트 경로를 확보한 뒤 이전 탐색 상태를 초기화한다.
	rootDirectory = std::move(directory);
	LoadFolderColors();
	currentDirectory.clear();
	currentEntries.clear();
	shouldClearThumbnails = true;

	// 이전 탐색에서 선택한 파일과 맵, UI 파일 열기 요청을 비운다.
	selectedFilePath.clear();
	requestedLevelPath.reset();
	requestedWidgetPath.reset();

	// 이전 폴더의 조회 결과와 오류 캐시를 모두 제거한다.
	directoryCache.clear();

	// 초기 폴더를 다시 열기 전에 이전 방문 기록과 위치를 초기화한다.
	history.clear();
	historyIndex = 0;

	// 초기 폴더 조회에 사용할 오류 변수는 오류가 없는 상태로 생성한다.
	std::error_code error;

	// Game/Content를 우선 조회하고, 실패하면 Engine/Content를 시도한다.
	return OpenInitialDirectory(error);
}

void ContentBrowserPanel::LoadFolderColors()
{
	folderColors.clear();

	std::filesystem::path filePath;
	if (!Paths::GetAbsolutePath(FolderColorsPath, filePath))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not resolve the folder color path");
		return;
	}

	// 아직 색을 지정한 적이 없으면 파일이 없으며, 이 경우 빈 표로 둔다.
	std::ifstream file(filePath);
	if (!file) { return; }

	std::string line;
	int lineNumber = 0;
	while (std::getline(file, line))
	{
		++lineNumber;

		// CRLF로 저장한 파일도 같은 결과가 되도록 줄 끝의 \r을 뺀다.
		if (!line.empty() && line.back() == '\r') { line.pop_back(); }
		if (line.empty()) { continue; }

		// Windows 폴더 이름에는 =가 들어갈 수 있지만 색에는 없으므로 마지막 =로 나눈다.
		const std::size_t separator = line.rfind('=');
		const bool hasParts = separator != std::string::npos && separator > 0 && line.size() - separator - 1 == 6;

		std::uint32_t rgb = 0;
		bool isValid = false;
		if (hasParts)
		{
			const char* hexBegin = line.data() + separator + 1;
			const char* hexEnd = line.data() + line.size();
			const std::from_chars_result result = std::from_chars(hexBegin, hexEnd, rgb, 16);
			isValid = result.ec == std::errc() && result.ptr == hexEnd;
		}

		if (!isValid)
		{
			Log::Write(LogLevel::Warning, "ContentBrowser", "Skipped invalid folder color line " + std::to_string(lineNumber));
			continue;
		}

		const std::string key = MakeFolderKey(std::string_view(line).substr(0, separator));
		folderColors[key] = rgb;
	}
}

std::optional<std::uint32_t> ContentBrowserPanel::FindFolderColor(std::string_view relativePath) const
{
	const auto it = folderColors.find(MakeFolderKey(relativePath));
	if (it == folderColors.end()) { return std::nullopt; }

	const std::uint32_t rgb = it->second;
	return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

bool ContentBrowserPanel::SaveFolderColors() const
{
	std::filesystem::path filePath;
	if (!Paths::GetAbsolutePath(FolderColorsPath, filePath))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not resolve the folder color path");
		return false;
	}

	std::error_code error;
	std::filesystem::create_directories(filePath.parent_path(), error);
	if (error)
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not create the folder color directory: " + error.message());
		return false;
	}

	// unordered_map은 순회 순서가 바뀔 수 있으므로 키 순서로 써서 같은 표가 항상 같은 파일이 되게 한다.
	std::vector<std::pair<std::string, std::uint32_t>> sortedColors(folderColors.begin(), folderColors.end());
	std::sort(sortedColors.begin(), sortedColors.end());

	std::ofstream file(filePath, std::ios::trunc);
	for (const auto& [key, rgb] : sortedColors)
	{
		file << std::format("{}={:06X}\n", key, rgb);
	}

	if (!file)
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not write the folder color file");
		return false;
	}

	return true;
}

void ContentBrowserPanel::DrawFolderColorMenu(std::string_view relativePath)
{
	if (!ImGui::BeginPopupContextItem("FolderColorMenu")) { return; }

	DrawFolderColorMenuItems(relativePath);

	ImGui::EndPopup();
}

void ContentBrowserPanel::DrawFolderColorMenuItems(std::string_view relativePath)
{
	const std::string key = MakeFolderKey(relativePath);
	const auto it = folderColors.find(key);
	const bool hasColor = it != folderColors.end();

	if (ImGui::BeginMenu("폴더 색"))
	{
		// 선택기 값은 따로 보관하지 않고 매 프레임 표의 값에서 만든다. 지정한 색이 없으면 흰색에서 시작한다.
		const std::uint32_t currentRgb = hasColor ? it->second : 0xFFFFFF;
		float rgbFloat[3] = {
			static_cast<float>((currentRgb >> 16) & 0xFF) / 255.0f,
			static_cast<float>((currentRgb >> 8) & 0xFF) / 255.0f,
			static_cast<float>(currentRgb & 0xFF) / 255.0f };

		// 끄는 동안에는 표만 바꿔 바로 보여 주고, 편집을 마친 순간에만 파일에 쓴다.
		if (ImGui::ColorPicker3("##FolderColor", rgbFloat, ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_DisplayHex))
		{
			const auto toByte = [](float value) { return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f); };
			folderColors[key] = (toByte(rgbFloat[0]) << 16) | (toByte(rgbFloat[1]) << 8) | toByte(rgbFloat[2]);
		}
		if (ImGui::IsItemDeactivatedAfterEdit())
		{
			SaveFolderColors();
		}

		ImGui::EndMenu();
	}

	if (ImGui::MenuItem("색 지우기", nullptr, false, hasColor))
	{
		folderColors.erase(key);
		SaveFolderColors();
	}
}

void ContentBrowserPanel::DrawEntryContextMenu(const ContentBrowserEntry& entry)
{
	if (!ImGui::BeginPopupContextItem("EntryContextMenu")) { return; }

	if (entry.type == ContentBrowserEntryType::Folder)
	{
		DrawFolderColorMenuItems(entry.relativePath);
		ImGui::Separator();
	}

	// 폴더와 맵은 AssetManager가 읽는 에셋이 아니라 다시 읽을 것이 없다.
	if (entry.type != ContentBrowserEntryType::Folder && entry.type != ContentBrowserEntryType::Map)
	{
		if (ImGui::MenuItem("Reimport")) { reimportRequest = entry.relativePath; }
		ImGui::Separator();
	}

	// 이름 창과 확인 창은 자식 영역 밖에서 열어야 하므로 여기서는 요청만 남긴다.
	// F2는 선택한 파일에만 동작하므로 폴더에는 단축키를 표시하지 않는다.
	if (ImGui::MenuItem("이름 바꾸기...", entry.type == ContentBrowserEntryType::Folder ? nullptr : "F2"))
	{
		renamePopupRequest = entry;
	}

	if (ImGui::MenuItem("삭제..."))
	{
		deletePopupRequest = entry;
	}

	ImGui::EndPopup();
}

bool ContentBrowserPanel::Refresh(std::error_code& outError)
{
	if (currentDirectory.empty())
	{
		outError = std::make_error_code(std::errc::operation_not_permitted);
		return false;
	}

	// 정상 조회 결과와 실패 결과를 모두 제거해 이후 요청 시 다시 조회하게 한다.
	directoryCache.clear();
	shouldClearThumbnails = true;

	// 폴더 재조회 결과를 보관하고 방문 기록은 추가하지 않는다.
	const bool refreshed = NavigateTo(currentDirectory, outError, false);

	// 폴더 조회가 실패했더라도 삭제되거나 접근할 수 없는 선택은 해제한다.
	ValidateSelection();

	return refreshed;
}

std::string ContentBrowserPanel::GetSelectedFilePath()
{
	// 삭제, 이동 또는 접근 오류로 무효해진 선택을 반환하지 않는다.
	ValidateSelection();

	return selectedFilePath;
}

void ContentBrowserPanel::Draw(const FileDragState& fileDrag)
{
	// 놓인 프레임에도 판정해야 어느 폴더에 놓였는지 알 수 있다.
	const bool isFileDragActive = fileDrag.isDragging || fileDrag.wasDropped;
	fileDropDirectory.clear();

	if (shouldClearThumbnails)
	{
		ClearThumbnails();
	}
	remainingThumbnailLoads = ThumbnailLoadsPerFrame;

	ValidateSelection();

	if (ImGui::Begin(WindowName))
	{
		// 툴바 내부의 배치와 개별 작업 오류 처리는 DrawToolbar에 맡긴다.
		const std::error_code toolbarError = DrawToolbar();

		ImGui::Separator();

		std::error_code folderError;
		std::error_code contentError;

		// 아래쪽 선택 경로 표시를 위한 한 줄 높이를 남긴다.
		const float footerHeight = ImGui::GetTextLineHeightWithSpacing();

		const ImVec2 availableSize = ImGui::GetContentRegionAvail();
		const float areaHeight = availableSize.y - footerHeight;
		const float areaWidth = availableSize.x - ImGui::GetStyle().ItemSpacing.x;

		// 영역 사이 간격을 제외하고 왼쪽에 약 25%를 배분한다.
		// 공간이 없을 때 0 또는 음수 크기가 남은 영역 전체로 해석되지 않도록 한다.
		if (areaWidth >= 16.0f && areaHeight > 0.0f)
		{
			const float folderWidth = areaWidth * 0.25f;

			// 두 영역은 각각 스크롤하며, 아래쪽 선택 상태는 함께 스크롤하지 않는다.
			if (ImGui::BeginChild("FolderArea", ImVec2(folderWidth, areaHeight), ImGuiChildFlags_Borders))
			{
				folderError = DrawFolderTree();
			}
			ImGui::EndChild();

			ImGui::SameLine();

			bool dropsIntoCurrentDirectory = false;

			// 트리에서 이동한 결과를 같은 프레임의 오른쪽 목록에 반영한다.
			if (ImGui::BeginChild("ContentArea", ImVec2(0.0f, areaHeight), ImGuiChildFlags_Borders))
			{
				// 현재 콘텐츠 창에만 스크롤 초기화를 요청하고, 처리한 요청은 해제한다.
				if (resetContentScroll)
				{
					ImGui::SetScrollY(0.0f);
					resetContentScroll = false;
				}

				contentError = DrawContentGrid();
				DrawContentContextMenu();

				// 콘텐츠 영역 위에 끌고 있으면 현재 폴더가 놓일 곳이다.
				if (isFileDragActive && !currentDirectory.empty() && ImGui::IsWindowHovered())
				{
					fileDropDirectory = currentDirectory;
					dropsIntoCurrentDirectory = true;
				}
			}
			ImGui::EndChild();

			// Hierarchy 객체를 콘텐츠 영역에 놓으면 현재 폴더에 Prefab을 만들도록 요청한다. EndChild 직후의 마지막 항목은 자식 영역 전체다.
			if (!currentDirectory.empty() && ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
				{
					// 프리팹은 루트 하나로 만든다. 여러 개를 여러 프리팹으로 만들지 하나로 묶을지는 정하지 않아 받지 않는다.
					const std::vector<ObjectID> droppedIDs = ReadDraggedObjectIDs(*payload);
					if (droppedIDs.size() == 1) { prefabDropRequest = ContentBrowserPrefabDrop{ droppedIDs[0], currentDirectory }; }
					else { Log::Write(LogLevel::Warning, "ContentBrowser", "Could not create a prefab: drop a single object"); }
				}
				ImGui::EndDragDropTarget();
			}

			if (dropsIntoCurrentDirectory)
			{
				// EndChild 직후의 마지막 항목은 자식 영역 전체다.
				// 굵기는 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
				ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 0.0f, ImDrawFlags_None, 2.0f * ImGui::GetStyle().FontScaleDpi);
			}
		}

		// 트리와 타일의 입력 처리 후 선택 상태를 표시한다.
		if (selectedFilePath.empty()) { ImGui::TextUnformatted("선택 항목 없음"); }
		else { ImGui::Text("선택: %s", selectedFilePath.c_str()); }

		// 우클릭 메뉴는 자식 영역 안에 있으므로, 이름 창은 오류 팝업과 같은 창 단계에서 연다.
		const std::error_code createError = DrawCreatePopup();

		// 받는 위치에 놓였으면 그 폴더로 가져온다. 목록을 다시 읽으므로 항목을 모두 그린 뒤에 한다.
		std::error_code importError;
		if (fileDrag.wasDropped && !fileDropDirectory.empty())
		{
			std::vector<std::string> conflictNames = FindImportConflicts(fileDrag.paths, fileDropDirectory);
			if (conflictNames.empty())
			{
				ImportFiles(fileDrag.paths, fileDropDirectory, false, importError);
			}
			else
			{
				// 놓인 경로는 다음 프레임에 지워지므로 묻는 동안 쓸 수 있게 옮겨 담는다.
				pendingImport = PendingImport{ fileDrag.paths, fileDropDirectory, std::move(conflictNames) };
				importPopupRequest = true;
			}
		}

		const std::error_code importPopupError = DrawImportPopup();

		// 목록을 다시 읽으므로 항목을 모두 그린 뒤에 한다.
		const std::error_code deleteError = DrawDeletePopup();

		// 선택한 파일이 있을 때만 F2를 받는다. 이 창에 포커스가 있을 때의 요청이라 Hierarchy의 전역 F2보다 먼저 받고,
		// 선택이 없으면 요청하지 않아 Hierarchy가 받는다. 폴더는 선택되지 않으므로 메뉴로만 바꾼다.
		if (!selectedFilePath.empty() && ImGui::Shortcut(ImGuiKey_F2) && !ImGui::GetIO().WantTextInput && ImGui::GetTopMostPopupModal() == nullptr)
		{
			const std::u8string selectedUtf8(selectedFilePath.begin(), selectedFilePath.end());
			const std::filesystem::path selectedPath(selectedUtf8);
			const std::u8string nameUtf8 = selectedPath.filename().generic_u8string();
			renamePopupRequest = ContentBrowserEntry{ std::string(nameUtf8.begin(), nameUtf8.end()), selectedFilePath, ClassifyFile(selectedPath) };
		}

		const std::error_code renameError = DrawRenamePopup();
		const std::error_code moveError = DrawMovePopup();

		// 툴바, 폴더 트리, 콘텐츠 조작, 항목 만들기, 가져오기, 삭제, 이름 바꾸기와 이동 실패를 공통 팝업으로 알린다.
		if (toolbarError || folderError || contentError || createError || importError || importPopupError || deleteError || renameError || moveError)
		{
			ImGui::OpenPopup("Content Browser Error");
		}

		// 상세 오류를 보관하지 않고 작업 실패 사실만 표시한다.
		if (ImGui::BeginPopup("Content Browser Error"))
		{
			ImGui::TextUnformatted("콘텐츠 브라우저 작업을 완료할 수 없습니다.");

			if (ImGui::Button("닫기"))
			{
				ImGui::CloseCurrentPopup();
			}

			ImGui::EndPopup();
		}
	}

	// Begin의 반환값과 관계없이 End를 호출해야 한다.
	ImGui::End();
}

const std::string& ContentBrowserPanel::GetFileDropDirectory() const
{
	return fileDropDirectory;
}

std::optional<std::string> ContentBrowserPanel::TakeLevelOpenRequest()
{
	return std::exchange(requestedLevelPath, std::nullopt);
}

std::optional<std::string> ContentBrowserPanel::TakeWidgetOpenRequest()
{
	return std::exchange(requestedWidgetPath, std::nullopt);
}

std::optional<std::string> ContentBrowserPanel::TakeMaterialOpenRequest()
{
	return std::exchange(requestedMaterialPath, std::nullopt);
}

std::optional<std::string> ContentBrowserPanel::TakeParticleEffectOpenRequest()
{
	return std::exchange(requestedParticleEffectPath, std::nullopt);
}

std::optional<ContentBrowserPrefabDrop> ContentBrowserPanel::TakePrefabDropRequest()
{
	return std::exchange(prefabDropRequest, std::nullopt);
}

std::optional<std::string> ContentBrowserPanel::TakeReimportRequest()
{
	return std::exchange(reimportRequest, std::nullopt);
}

std::error_code ContentBrowserPanel::DrawToolbar()
{
	std::error_code error;

	const ImGuiStyle& style = ImGui::GetStyle();

	// 버튼 한 줄, 위아래 여백과 가로 스크롤바가 들어갈 높이를 확보한다.
	const float toolbarHeight = ImGui::GetFrameHeight() + style.WindowPadding.y * 2.0f + style.ScrollbarSize;

	// 툴바만 가로 스크롤되도록 콘텐츠 영역과 분리한다.
	if (ImGui::BeginChild("ToolbarArea", ImVec2(0.0f, toolbarHeight), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
	{
		const std::error_code navigationError = DrawNavigationButtons();

		ImGui::SameLine();
		const std::error_code breadcrumbError = DrawBreadcrumb();

		ImGui::SameLine();
		DrawSearchInput();

		ImGui::SameLine();
		const std::error_code refreshError = DrawRefreshButton();

		// 뒤의 정상 결과가 앞서 발생한 오류를 덮어쓰지 않도록 한다.
		if (navigationError)
		{
			error = navigationError;
		}
		else if (breadcrumbError)
		{
			error = breadcrumbError;
		}
		else if (refreshError)
		{
			error = refreshError;
		}
	}

	// BeginChild의 반환값과 관계없이 호출한다.
	ImGui::EndChild();

	return error;
}

std::error_code ContentBrowserPanel::DrawNavigationButtons()
{
	std::error_code error;

	// 이전 기록이 없으면 버튼을 비활성화한다.
	ImGui::BeginDisabled(!CanGoBack());
	if (ImGui::Button("<"))
	{
		GoBack(error);
	}
	ImGui::EndDisabled();

	ImGui::SameLine();

	ImGui::BeginDisabled(!CanGoForward());
	if (ImGui::Button(">"))
	{
		GoForward(error);
	}
	ImGui::EndDisabled();

	ImGui::SameLine();

	// Content 루트에서는 상위 폴더 이동 버튼을 비활성화한다.
	ImGui::BeginDisabled(!CanGoUp());
	if (ImGui::Button("상위 폴더"))
	{
		GoUp(error);
	}
	ImGui::EndDisabled();

	return error;
}

std::error_code ContentBrowserPanel::DrawRefreshButton()
{
	std::error_code error;

	// 다시 조회할 현재 폴더가 있을 때만 버튼 입력을 허용한다.
	ImGui::BeginDisabled(currentDirectory.empty());

	if (ImGui::Button("새로 고침"))
	{
		Refresh(error);
	}

	ImGui::EndDisabled();

	return error;
}

std::error_code ContentBrowserPanel::DrawBreadcrumb()
{
	std::error_code error;

	if (currentDirectory.empty())
	{
		ImGui::TextUnformatted("선택한 폴더 없음");
		return error;
	}

	// 경로를 그리는 도중 현재 폴더를 변경하지 않도록 복사본을 순회한다.
	const std::u8string pathUtf8(currentDirectory.begin(), currentDirectory.end());
	const std::filesystem::path directory(pathUtf8);

	std::filesystem::path breadcrumbPath;
	std::string requestedDirectory;
	int depth = 0;

	for (const std::filesystem::path& part : directory)
	{
		// 끝 구분자로 만들어지는 빈 요소는 표시하지 않는다.
		if (part.empty()) { continue; }

		breadcrumbPath /= part;

		const std::u8string nameUtf8 = part.generic_u8string();
		const std::string name(nameUtf8.begin(), nameUtf8.end());

		if (depth > 0)
		{
			ImGui::SameLine();
			ImGui::TextUnformatted("/");
			ImGui::SameLine();
		}

		if (depth == 0)
		{
			// Game 또는 Engine 자체는 허용된 Content 탐색 경로가 아니다.
			ImGui::TextUnformatted(name.c_str());
		}
		else
		{
			const std::u8string breadcrumbUtf8 = breadcrumbPath.generic_u8string();
			const std::string buttonPath(breadcrumbUtf8.begin(), breadcrumbUtf8.end());

			// 같은 이름의 구간도 전체 상대 경로로 구분한다.
			ImGui::PushID(buttonPath.c_str());

			if (ImGui::SmallButton(name.c_str()))
			{
				requestedDirectory = buttonPath;
			}

			ImGui::PopID();
		}

		++depth;
	}

	// 경로 표시를 마친 뒤 이동해 이번 순회의 경로와 상태 변경을 분리한다.
	if (!requestedDirectory.empty())
	{
		NavigateTo(requestedDirectory, error, true);
	}

	return error;
}

void ContentBrowserPanel::DrawSearchInput()
{
	// 툴바 전체 배치를 구성하기 전까지 사용할 입력창 너비다. 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	ImGui::SetNextItemWidth(200.0f * ImGui::GetStyle().FontScaleDpi);

	ImGui::InputTextWithHint("##ContentSearch", "검색...", &searchText);
}

bool ContentBrowserPanel::MatchesSearch(const ContentBrowserEntry& entry) const
{
	std::string query = searchText;

	if (query.empty()) { return true; }

	std::string name = entry.name;

	// 검색어는 경로가 아니므로 경로 정규화 없이 ASCII 영문만 소문자로 바꾼다.
	for (char& character : query)
	{
		if (character >= 'A' && character <= 'Z')
		{
			character = static_cast<char>(character + ('a' - 'A'));
		}
	}

	for (char& character : name)
	{
		if (character >= 'A' && character <= 'Z')
		{
			character = static_cast<char>(character + ('a' - 'A'));
		}
	}

	return name.find(query) != std::string::npos;
}

void ContentBrowserPanel::CollectSearchResults(std::string_view relativePath, std::vector<ContentBrowserEntry>& outEntries)
{
	// 캐시에 폴더가 추가되어도 unordered_map 원소의 참조는 유지되므로 순회 중 재귀 호출이 안전하다.
	const ContentBrowserDirectoryCache& cache = GetDirectoryEntries(relativePath);
	if (cache.error) { return; }

	for (const ContentBrowserEntry& entry : cache.entries)
	{
		if (MatchesSearch(entry)) { outEntries.push_back(entry); }

		// ReadDirectory가 링크를 제외하므로 폴더가 서로를 가리켜 끝없이 도는 일은 없다.
		if (entry.type == ContentBrowserEntryType::Folder) { CollectSearchResults(entry.relativePath, outEntries); }
	}
}

const ContentBrowserPanel::Thumbnail* ContentBrowserPanel::FindOrPrepareThumbnail(const ContentBrowserEntry& entry)
{
	if (shouldClearThumbnails) { return nullptr; }

	const std::string key = Paths::MakeAssetKey(entry.relativePath);
	const auto cached = thumbnails.find(key);
	if (cached != thumbnails.end())
	{
		return cached->second.textureName.empty() ? nullptr : &cached->second;
	}

	if (remainingThumbnailLoads == 0) { return nullptr; }
	--remainingThumbnailLoads;

	Thumbnail& thumbnail = thumbnails.try_emplace(key).first->second;
	PrepareThumbnail(entry, thumbnail);
	return thumbnail.textureName.empty() ? nullptr : &thumbnail;
}

void ContentBrowserPanel::PrepareThumbnail(const ContentBrowserEntry& entry, Thumbnail& thumbnail) const
{
	std::filesystem::path filePath;
	std::error_code error;
	if (!ResolveFile(entry.relativePath, filePath, error)) { return; }

	Image original;
	if (!ImageLoader::LoadImageFile(filePath, original)) { return; }
	Image image = CreateThumbnailImage(std::move(original));

	const std::u8string pathUtf8(entry.relativePath.begin(), entry.relativePath.end());
	const std::filesystem::path relativePath(pathUtf8);
	std::wstring textureName = L"Editor.ContentThumbnail." + std::to_wstring(thumbnailGeneration) + L"." + relativePath.native();

	Hakko::DataHub::Texture texture{};
	texture.data.format = Hakko::DataHub::TextureReadFormat::RGBA8_SRGB;
	texture.data.textureType = Hakko::DataHub::TextureType_2D;
	texture.data.width = image.width;
	texture.data.height = image.height;
	texture.data.depth = 1;
	texture.data.mipLevels = 1;
	texture.data.arraySize = 1;
	texture.usage = Hakko::DataHub::TextureUsage_ReadOnly;
	const std::uint32_t rowPitch = image.width * static_cast<std::uint32_t>(BytesPerPixel);
	texture.subresources.push_back({ .offset = 0, .rowPitch = rowPitch, .slicePitch = rowPitch * image.height });
	texture.rawData = std::move(image.pixels);

	if (Hakko::DataHub::CreateTexture(textureName.c_str(), std::move(texture)) == 0)
	{
		Log::Write(LogLevel::Error, "ContentBrowser", "Failed to register thumbnail: " + entry.relativePath);
		return;
	}

	Hakko::DataHub::RTB_UpdateResources upload{};
	upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
	Hakko::DataHub::SendRTB(upload);

	thumbnail = Thumbnail{ std::move(textureName), image.width, image.height };
}

void ContentBrowserPanel::ClearThumbnails()
{
	bool releaseRequested = false;
	for (const auto& [path, thumbnail] : thumbnails)
	{
		if (thumbnail.textureName.empty()) { continue; }

		if (Hakko::DataHub::ReleaseTexture(thumbnail.textureName))
		{
			releaseRequested = true;
		}
		else
		{
			Log::Write(LogLevel::Error, "ContentBrowser", "Failed to release thumbnail: " + path);
		}
	}

	if (releaseRequested)
	{
		Hakko::DataHub::RTB_UpdateResources release{};
		release.command = Hakko::DataHub::RTBCMD_Release_Resource;
		Hakko::DataHub::SendRTB(release);
	}

	thumbnails.clear();
	++thumbnailGeneration;
	shouldClearThumbnails = false;
}

void ContentBrowserPanel::ShutdownThumbnails()
{
	ClearThumbnails();
}

std::error_code ContentBrowserPanel::DrawEntryTile(const ContentBrowserEntry& entry, float tileWidth, std::string& outRequestedDirectory)
{
	std::error_code error;

	const bool isFolder = entry.type == ContentBrowserEntryType::Folder;
	bool isSelected = false;

	if (!isFolder)
	{
		const std::string selectedKey = Paths::MakeAssetKey(selectedFilePath);
		const std::string entryKey = Paths::MakeAssetKey(entry.relativePath);

		isSelected = selectedKey == entryKey;
	}

	const ImVec2 tilePosition = ImGui::GetCursorScreenPos();
	// 타일 치수는 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	const float dpi = ImGui::GetStyle().FontScaleDpi;
	const float tilePadding = 6.0f * dpi;
	const float thumbnailHeight = 42.0f * dpi;
	const float nameSpacing = 4.0f * dpi;
	const ImVec2 tileSize(tileWidth, tilePadding * 2.0f + thumbnailHeight + nameSpacing + ImGui::GetFontSize() * 2.0f);

	// 표시 이름과 별개로 전체 상대 경로를 ID에 사용한다.
	ImGui::PushID(entry.relativePath.c_str());

	// 타일 전체가 클릭 영역이며 선택 상태에 따라 배경을 표시한다.
	if (ImGui::Selectable("##Tile", isSelected, ImGuiSelectableFlags_AllowDoubleClick, tileSize))
	{
		if (isFolder)
		{
			// 순회 중 목록이 교체되지 않도록 실제 이동은 호출자에게 맡긴다.
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				outRequestedDirectory = entry.relativePath;
			}
		}
		else
		{
			const bool selected = SelectFile(entry.relativePath, error);
			if (selected && entry.type == ContentBrowserEntryType::Map && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				requestedLevelPath = entry.relativePath;
			}
			if (selected && entry.type == ContentBrowserEntryType::Widget && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				requestedWidgetPath = entry.relativePath;
			}
			if (selected && entry.type == ContentBrowserEntryType::Material && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				requestedMaterialPath = entry.relativePath;
			}
			if (selected && entry.type == ContentBrowserEntryType::ParticleEffect && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				requestedParticleEffectPath = entry.relativePath;
			}
		}
	}

	// 타일에는 아이콘만 그리므로 유형 이름을 알리고, 검색 결과의 같은 이름 항목을 구별하도록 전체 경로를 함께 보여 준다.
	ImGui::SetItemTooltip("%s\n%s", GetEntryTypeLabel(entry.type), entry.relativePath.c_str());

	// 메뉴는 바로 앞 항목인 타일 기준으로 열리므로 끌기 처리보다 먼저 부른다.
	DrawEntryContextMenu(entry);

	// glTF 모델도 LoadPrefab이 그대로 Prefab으로 만들므로 Prefab 파일처럼 뷰포트에 놓을 수 있다.
	const bool canPlace = entry.type == ContentBrowserEntryType::Prefab || entry.type == ContentBrowserEntryType::Model;
	if (ImGui::BeginDragDropSource())
	{
		// 뷰포트는 Prefab 종류만 받는다. 폴더는 두 종류를 모두 받아 옮긴다.
		const char* payloadType = canPlace ? PrefabDragPayloadType : ContentEntryDragPayloadType;
		ImGui::SetDragDropPayload(payloadType, entry.relativePath.data(), entry.relativePath.size(), ImGuiCond_Once);
		ImGui::TextUnformatted(entry.name.c_str());
		ImGui::EndDragDropSource();
	}

	if (isFolder) { AcceptEntryDrop(entry.relativePath); }

	const ImVec2 tileEnd(tilePosition.x + tileSize.x, tilePosition.y + tileSize.y);
	const bool isTileVisible = ImGui::IsRectVisible(tilePosition, tileEnd);
	ImVec2 textPosition(tilePosition.x + tilePadding, tilePosition.y + tilePadding);
	ImDrawList* drawList = ImGui::GetWindowDrawList();

	const Thumbnail* thumbnail = nullptr;
	const bool isImage = entry.type == ContentBrowserEntryType::Image;
	if (isImage && isTileVisible)
	{
		thumbnail = FindOrPrepareThumbnail(entry);
	}

	const Hakko::DataHub::TexID textureID = thumbnail != nullptr ? Hakko::DataHub::GetTexId(thumbnail->textureName) : 0;
	if (textureID != 0)
	{
		const float availableWidth = tileWidth - tilePadding * 2.0f;
		const float imageWidth = static_cast<float>(thumbnail->width);
		const float imageHeight = static_cast<float>(thumbnail->height);
		const float scale = (std::min)(availableWidth / imageWidth, thumbnailHeight / imageHeight);
		const ImVec2 imageSize(imageWidth * scale, imageHeight * scale);
		const ImVec2 imageMin(tilePosition.x + (tileWidth - imageSize.x) * 0.5f, textPosition.y + (thumbnailHeight - imageSize.y) * 0.5f);
		const ImVec2 imageMax(imageMin.x + imageSize.x, imageMin.y + imageSize.y);
		drawList->AddImage(static_cast<ImTextureID>(textureID), imageMin, imageMax);
	}
	else
	{
		// 썸네일이 없거나 아직 읽지 않았으면 같은 자리에 유형 아이콘을 그린다.
		const float iconSize = 32.0f * dpi;
		const char* icon = GetEntryTypeIcon(entry.type);
		const ImVec2 iconExtent = ImGui::GetFont()->CalcTextSizeA(iconSize, FLT_MAX, 0.0f, icon);
		const ImVec2 iconPosition(tilePosition.x + (tileWidth - iconExtent.x) * 0.5f, textPosition.y + (thumbnailHeight - iconExtent.y) * 0.5f);
		const std::optional<std::uint32_t> folderColor = isFolder ? FindFolderColor(entry.relativePath) : std::nullopt;
		const ImU32 iconColor = folderColor ? *folderColor : ImGui::GetColorU32(ImGuiCol_Text);
		drawList->AddText(ImGui::GetFont(), iconSize, iconPosition, iconColor, icon);
	}
	if (isTileVisible)
	{
		textPosition.y += thumbnailHeight + nameSpacing;
		// 이름에 ##가 있어도 그대로 표시하고 타일 밖으로 그리지 않는다.
		drawList->PushClipRect(tilePosition, tileEnd, true);
		DrawTileName(*drawList, ImVec2(tilePosition.x, textPosition.y), tileWidth, tilePadding, entry.name);
		drawList->PopClipRect();
	}

	ImGui::PopID();

	return error;
}

std::error_code ContentBrowserPanel::DrawContentGrid()
{
	std::error_code error;

	if (currentDirectory.empty())
	{
		ImGui::TextUnformatted("선택한 폴더가 없습니다.");
		return error;
	}

	const float availableWidth = ImGui::GetContentRegionAvail().x;
	// 아래 너비들은 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	const float dpi = ImGui::GetStyle().FontScaleDpi;

	// 타일 내부 여백과 텍스트 영역을 확보할 수 없는 너비에서는 그리지 않는다.
	if (availableWidth < 24.0f * dpi) { return error; }

	const float preferredTileWidth = 128.0f * dpi;
	const float spacing = ImGui::GetStyle().ItemSpacing.x;

	int columnCount = static_cast<int>((availableWidth + spacing) / (preferredTileWidth + spacing));
	if (columnCount < 1)
	{
		columnCount = 1;
	}

	// 열 사이 간격을 제외한 너비를 각 타일에 균등하게 배분한다.
	const float tileWidth = (availableWidth - spacing * (columnCount - 1)) / columnCount;

	int column = 0;
	int visibleCount = 0;
	std::string requestedDirectory;

	// 검색어가 있으면 하위 폴더까지 모은 결과를 그린다. 아래의 폴더 이동이 캐시를 바꾸므로 참조가 아닌 복사본으로 둔다.
	const bool isSearching = !searchText.empty();
	std::vector<ContentBrowserEntry> searchResults;
	if (isSearching) { CollectSearchResults(currentDirectory, searchResults); }

	for (const ContentBrowserEntry& entry : isSearching ? searchResults : currentEntries)
	{
		if (column > 0)
		{
			ImGui::SameLine();
		}

		const std::error_code tileError = DrawEntryTile(entry, tileWidth, requestedDirectory);

		// 뒤의 정상 항목이 앞서 발생한 오류를 덮어쓰지 않도록 한다.
		if (tileError && !error)
		{
			error = tileError;
		}

		++visibleCount;
		++column;

		if (column == columnCount)
		{
			column = 0;
		}
	}

	if (visibleCount == 0)
	{
		ImGui::TextUnformatted(currentEntries.empty() ? "이 폴더는 비어 있습니다." : "검색 결과가 없습니다.");
	}

	// NavigateTo가 현재 목록을 교체하므로 항목 순회가 끝난 뒤 호출한다.
	if (!requestedDirectory.empty())
	{
		std::error_code navigationError;

		// 검색 결과의 폴더로 들어가면 그 폴더의 전체 내용을 보여 주도록 검색어를 비운다.
		if (NavigateTo(requestedDirectory, navigationError, true) && isSearching) { searchText.clear(); }

		if (!error)
		{
			error = navigationError;
		}
	}

	return error;
}

void ContentBrowserPanel::DrawFolderNode(std::string_view relativePath, std::string_view displayName, std::string& outRequestedDirectory)
{
	const std::string path(relativePath);
	const std::string name(displayName);

	const std::string key = MakeFolderKey(path);
	const std::string currentKey = MakeFolderKey(currentDirectory);

	// 삼각형으로만 펼침 상태를 바꾸고, 이름 클릭은 폴더 이동에 사용한다.
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

	if (key == currentKey)
	{
		flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 트리에는 폴더 아이콘이 없으므로 지정한 색을 이름 글자와 펼침 삼각형에 쓴다.
	const std::optional<std::uint32_t> folderColor = FindFolderColor(path);
	if (folderColor) { ImGui::PushStyleColor(ImGuiCol_Text, *folderColor); }

	// 표시 이름과 별개로 전체 경로를 노드 ID에 사용한다.
	const bool isOpen = ImGui::TreeNodeEx(path.c_str(), flags, "%s", name.c_str());

	if (folderColor) { ImGui::PopStyleColor(); }

	// 펼침 상태를 바꾼 삼각형 클릭은 이동 요청으로 처리하지 않는다.
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
	{
		outRequestedDirectory = path;
	}

	// 놓기 판정도 바로 앞 항목인 노드 기준이므로 메뉴보다 먼저 부른다.
	AcceptEntryDrop(path);

	// 메뉴 안의 항목이 바로 앞 항목을 바꾸므로 노드 클릭 판정을 마친 뒤 부른다.
	DrawFolderColorMenu(path);

	if (isOpen)
	{
		// 접힌 폴더의 내부는 조회하지 않는다. 실패 결과도 캐시에서 재사용한다.
		const ContentBrowserDirectoryCache& cache = GetDirectoryEntries(path);

		if (cache.error)
		{
			ImGui::TextDisabled("이 폴더를 읽을 수 없습니다.");
		}
		else
		{
			for (const ContentBrowserEntry& entry : cache.entries)
			{
				if (entry.type != ContentBrowserEntryType::Folder) { continue; }

				DrawFolderNode(entry.relativePath, entry.name, outRequestedDirectory);
			}
		}

		ImGui::TreePop();
	}
}

void ContentBrowserPanel::DrawContentContextMenu()
{
	if (currentDirectory.empty()) { return; }

	// 타일 위 우클릭은 타일이 직접 연다.
	if (!ImGui::BeginPopupContextWindow("ContentContextMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) { return; }

	if (ImGui::MenuItem("새 폴더..."))
	{
		createPopupRequest = ContentBrowserCreateKind::Folder;
	}

	const std::u8string directoryUtf8(currentDirectory.begin(), currentDirectory.end());
	const bool canCreateMap = HasMapsFolder(std::filesystem::path(directoryUtf8));
	if (ImGui::MenuItem("새 맵...", nullptr, false, canCreateMap))
	{
		createPopupRequest = ContentBrowserCreateKind::Map;
	}
	// Maps 밖의 .json은 맵으로 분류되지 않아 만든 맵을 열 수 없으므로 막는다.
	if (!canCreateMap) { ImGui::SetItemTooltip("맵은 Maps 폴더 안에서만 만들 수 있습니다."); }

	if (ImGui::MenuItem("새 재질..."))
	{
		createPopupRequest = ContentBrowserCreateKind::Material;
	}

	if (ImGui::MenuItem("새 파티클 효과..."))
	{
		createPopupRequest = ContentBrowserCreateKind::ParticleEffect;
	}

	if (ImGui::MenuItem("새 위젯..."))
	{
		createPopupRequest = ContentBrowserCreateKind::Widget;
	}

	ImGui::EndPopup();
}

std::error_code ContentBrowserPanel::DrawCreatePopup()
{
	std::error_code error;

	if (createPopupRequest)
	{
		createKind = *std::exchange(createPopupRequest, std::nullopt);

		const std::string_view defaultName = GetCreateDefaultName(createKind);
		createNameBuffer = defaultName;

		ImGui::OpenPopup(GetCreatePopupTitle(createKind));
	}

	const char* title = GetCreatePopupTitle(createKind);
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return error; }

	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	const bool enterPressed = ImGui::InputText("이름", &createNameBuffer, ImGuiInputTextFlags_EnterReturnsTrue);

	const std::string& name = createNameBuffer;
	const std::string relativePath = currentDirectory + "/" + MakeCreateFileName(createKind, name);

	// 미리 보기용 검사다. 실제 만들 때 CreateEntry가 경로 경계와 함께 다시 검사한다.
	const char* problem = Paths::FindFileNameProblem(name);
	if (problem == nullptr)
	{
		const std::u8string relativePathUtf8(relativePath.begin(), relativePath.end());
		std::error_code existsError;
		if (std::filesystem::exists(rootDirectory / std::filesystem::path(relativePathUtf8), existsError)) { problem = "같은 이름의 항목이 이미 있습니다."; }
		else if (existsError) { problem = "같은 이름의 항목이 있는지 확인할 수 없습니다."; }
	}
	ImGui::TextDisabled("%s", problem != nullptr ? problem : relativePath.c_str());

	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button("만들기") || (enterPressed && problem == nullptr))
	{
		CreateEntry(createKind, name, error);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); }

	ImGui::EndPopup();

	return error;
}

bool ContentBrowserPanel::CreateEntry(ContentBrowserCreateKind kind, std::string_view name, std::error_code& outError)
{
	if (Paths::FindFileNameProblem(name) != nullptr)
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	const std::u8string directoryUtf8(currentDirectory.begin(), currentDirectory.end());
	if (kind == ContentBrowserCreateKind::Map && !HasMapsFolder(std::filesystem::path(directoryUtf8)))
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	// 폴더 이동과 같은 경계 검사를 거쳐 Content 밖이나 링크 너머에 만들지 않는다.
	std::filesystem::path directory;
	if (!ResolveDirectory(currentDirectory, directory, outError)) { return false; }

	const std::string fileName = MakeCreateFileName(kind, name);
	const std::u8string fileNameUtf8(fileName.begin(), fileName.end());
	const std::filesystem::path target = directory / std::filesystem::path(fileNameUtf8);

	// 덮어쓰면 기존 맵이나 폴더 내용이 바뀌므로 거절한다. Windows는 대소문자만 다른 이름도 같은 항목으로 찾는다.
	const bool exists = std::filesystem::exists(target, outError);
	if (outError) { return false; }
	if (exists)
	{
		outError = std::make_error_code(std::errc::file_exists);
		return false;
	}

	if (kind == ContentBrowserCreateKind::Folder)
	{
		// 검사와 만들기 사이에 다른 프로그램이 같은 이름을 만들면 오류 없이 false가 나온다.
		if (!std::filesystem::create_directory(target, outError))
		{
			if (!outError) { outError = std::make_error_code(std::errc::file_exists); }
			return false;
		}
	}
	else if (kind == ContentBrowserCreateKind::Map)
	{
		// 객체가 없는 빈 Level이라 에셋 참조를 쓰지 않는다. 실패 이유는 SaveLevelFile이 로그로 남긴다.
		if (!SaveLevelFile(target, SceneSnapshot{}, AssetManager::Get()))
		{
			outError = std::make_error_code(std::errc::io_error);
			return false;
		}
	}
	else if (kind == ContentBrowserCreateKind::Material)
	{
		// 값이 없는 재질이라 base와 텍스처 없이 기본값으로 그린다.
		if (!WriteMaterialFileDefinition(target, MaterialFileDefinition{}))
		{
			outError = std::make_error_code(std::errc::io_error);
			return false;
		}
	}
	else if (kind == ContentBrowserCreateKind::Widget)
	{
		// 루트만 있는 UI다. 화면 전체를 덮는 CanvasPanel이라 자식을 앵커로 배치할 수 있다. 실패 이유는 WriteWidgetTreeFile이 로그로 남긴다.
		WidgetNodeData root;
		root.typeName = "CanvasPanel";
		if (!WriteWidgetTreeFile(target, root, AssetManager::Get()))
		{
			outError = std::make_error_code(std::errc::io_error);
			return false;
		}
	}
	else
	{
		// 기본값 그대로의 효과다. 모든 항목을 적어 두어 파일에서 바로 고칠 수 있다. 실패 이유는 WriteParticleEffectFile이 로그로 남긴다.
		if (!WriteParticleEffectFile(target, ParticleSettings{}))
		{
			outError = std::make_error_code(std::errc::io_error);
			return false;
		}
	}

	// 항목은 이미 만들어졌으므로 새로고침이나 선택 실패는 로그만 남기고 성공으로 본다.
	std::error_code refreshError;
	if (!Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not refresh after creating: " + fileName);
		return true;
	}

	if (kind != ContentBrowserCreateKind::Folder)
	{
		std::error_code selectError;
		SelectFile(currentDirectory + "/" + fileName, selectError);
	}

	return true;
}

bool ContentBrowserPanel::ImportFiles(const std::vector<std::filesystem::path>& sourcePaths, std::string_view directory, bool overwriteExisting, std::error_code& outError)
{
	// 폴더 이동과 같은 경계 검사를 거쳐 Content 밖이나 링크 너머로 복사하지 않는다.
	std::filesystem::path targetDirectory;
	if (!ResolveDirectory(directory, targetDirectory, outError)) { return false; }

	const std::filesystem::copy_options options = std::filesystem::copy_options::recursive
		| (overwriteExisting ? std::filesystem::copy_options::overwrite_existing : std::filesystem::copy_options::skip_existing);

	for (const std::filesystem::path& source : sourcePaths)
	{
		// 드라이브 루트(D:\)는 이름이 없어 복사할 대상 이름을 정할 수 없다.
		if (!source.has_filename()) { continue; }

		std::error_code itemError;
		// 이미 대상 폴더에 있는 항목과, 대상 폴더를 품은 폴더는 자기 자신으로 복사하게 되므로 건너뛴다.
		if (IsSameOrInside(targetDirectory, source, itemError)) { continue; }

		if (!itemError)
		{
			std::filesystem::copy(source, targetDirectory / source.filename(), options, itemError);
		}

		if (itemError)
		{
			Log::Write(LogLevel::Warning, "ContentBrowser", "Could not import '" + ToUtf8(source) + "': " + itemError.message());
			if (!outError) { outError = itemError; }
		}
	}

	// 일부만 복사된 경우에도 새 파일이 보이도록 다시 읽는다. 실패해도 복사 결과는 그대로다.
	std::error_code refreshError;
	if (!Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", "Could not refresh after importing.");
	}

	return !outError;
}

std::vector<std::string> ContentBrowserPanel::FindImportConflicts(const std::vector<std::filesystem::path>& sourcePaths, std::string_view directory) const
{
	std::vector<std::string> conflictNames;

	// 폴더를 확인하지 못하면 겹침 없이 돌려준다. 이어지는 ImportFiles가 같은 이유로 실패해 오류를 알린다.
	std::error_code error;
	std::filesystem::path targetDirectory;
	if (!ResolveDirectory(directory, targetDirectory, error)) { return conflictNames; }

	for (const std::filesystem::path& source : sourcePaths)
	{
		if (!source.has_filename()) { continue; }

		// ImportFiles가 건너뛰는 항목은 묻지 않는다.
		std::error_code itemError;
		if (IsSameOrInside(targetDirectory, source, itemError) || itemError) { continue; }

		if (std::filesystem::exists(targetDirectory / source.filename(), itemError))
		{
			conflictNames.push_back(ToUtf8(source.filename()));
		}
	}

	return conflictNames;
}

std::error_code ContentBrowserPanel::DrawImportPopup()
{
	std::error_code error;

	if (importPopupRequest)
	{
		importPopupRequest = false;
		ImGui::OpenPopup(ImportPopupTitle);
	}

	if (!ImGui::BeginPopupModal(ImportPopupTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return error; }

	ImGui::Text("가져올 항목 %zu개 중 %zu개가 이 폴더에 이미 있습니다.", pendingImport.sourcePaths.size(), pendingImport.conflictNames.size());

	// 이름이 많으면 창이 화면을 넘지 않도록 앞의 몇 개만 보여 준다.
	constexpr std::size_t MaxListedNames = 8;
	for (std::size_t index = 0; index < pendingImport.conflictNames.size() && index < MaxListedNames; ++index)
	{
		ImGui::BulletText("%s", pendingImport.conflictNames[index].c_str());
	}
	if (pendingImport.conflictNames.size() > MaxListedNames)
	{
		ImGui::TextDisabled("외 %zu개", pendingImport.conflictNames.size() - MaxListedNames);
	}

	bool shouldClose = false;
	if (ImGui::Button("덮어쓰기"))
	{
		ImportFiles(pendingImport.sourcePaths, pendingImport.directory, true, error);
		shouldClose = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("건너뛰기"))
	{
		ImportFiles(pendingImport.sourcePaths, pendingImport.directory, false, error);
		shouldClose = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { shouldClose = true; }

	if (shouldClose)
	{
		pendingImport = PendingImport{};
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();

	return error;
}

std::error_code ContentBrowserPanel::DrawDeletePopup()
{
	std::error_code error;

	if (deletePopupRequest)
	{
		deleteTarget = *std::exchange(deletePopupRequest, std::nullopt);
		ImGui::OpenPopup(DeletePopupTitle);
	}

	if (!ImGui::BeginPopupModal(DeletePopupTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return error; }

	const bool isFolder = deleteTarget.type == ContentBrowserEntryType::Folder;

	ImGui::TextUnformatted(deleteTarget.relativePath.c_str());
	ImGui::TextUnformatted(isFolder ? "폴더와 그 안의 모든 항목을 휴지통으로 보냅니다." : "이 파일을 휴지통으로 보냅니다.");
	// 참조는 검사하지 않으므로 지운 뒤 깨질 수 있음을 미리 알린다.
	ImGui::TextDisabled("이 항목을 쓰는 맵, 프리팹, 재질은 고쳐지지 않습니다.");
	// 열린 맵이 직접 가리키는 에셋은 옛 경로의 파일이 없어 저장이 실패한다.
	ImGui::TextDisabled("열려 있는 맵이 이 항목을 쓰면 맵을 저장하지 못할 수 있습니다. 휴지통에서 되살리면 다시 저장됩니다.");

	bool shouldClose = false;
	if (ImGui::Button("삭제"))
	{
		DeleteEntry(deleteTarget.relativePath, isFolder, error);
		shouldClose = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { shouldClose = true; }

	if (shouldClose)
	{
		deleteTarget = ContentBrowserEntry{};
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();

	return error;
}

bool ContentBrowserPanel::DeleteEntry(std::string_view relativePath, bool isFolder, std::error_code& outError)
{
	const std::string key = MakeFolderKey(relativePath);

	// ResolveDirectory는 Content 루트도 허용하므로 루트 자체는 여기서 막는다.
	if (key == "game/content" || key == "engine/content")
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	// 폴더 이동, 파일 선택과 같은 경계 검사를 거쳐 Content 밖이나 링크 너머를 지우지 않는다.
	std::filesystem::path target;
	const bool resolved = isFolder ? ResolveDirectory(relativePath, target, outError) : ResolveFile(relativePath, target, outError);
	if (!resolved) { return false; }

	// SHFileOperationW는 널 문자 두 개로 끝나는 절대 경로 목록을 받는다.
	std::wstring from = target.wstring();
	from.push_back(L'\0');

	SHFILEOPSTRUCTW operation{};
	operation.wFunc = FO_DELETE;
	operation.pFrom = from.c_str();
	// 휴지통으로 보내고, 셸의 확인 창, 진행 창과 오류 창은 띄우지 않는다.
	operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;

	const int result = SHFileOperationW(&operation);
	if (result != 0 || operation.fAnyOperationsAborted)
	{
		// 반환값은 셸 전용 코드라 GetLastError 값으로 풀 수 없어 숫자만 남긴다.
		Log::Write(LogLevel::Warning, "ContentBrowser", std::format("Could not delete (shell code {}): {}", result, relativePath));
		outError = std::make_error_code(std::errc::io_error);
		return false;
	}

	if (isFolder)
	{
		// 지운 폴더와 그 아래 폴더의 색 지정이 설정 파일에 남지 않게 한다.
		const std::string childPrefix = key + "/";
		const std::size_t erasedCount = std::erase_if(folderColors, [&](const auto& item) { return item.first == key || item.first.starts_with(childPrefix); });
		if (erasedCount > 0) { SaveFolderColors(); }
	}

	// 항목은 이미 지워졌으므로 새로고침 실패는 로그만 남기고 성공으로 본다. Refresh가 지워진 파일의 선택도 해제한다.
	std::error_code refreshError;
	if (!Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", std::format("Could not refresh after deleting: {}", relativePath));
	}

	return true;
}

bool ContentBrowserPanel::RenameEntry(std::string_view relativePath, bool isFolder, std::string_view newName, std::error_code& outError)
{
	if (Paths::FindFileNameProblem(newName) != nullptr)
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	const std::string oldKey = MakeFolderKey(relativePath);

	// ResolveDirectory는 Content 루트도 허용하므로 루트 자체는 여기서 막는다.
	if (oldKey == "game/content" || oldKey == "engine/content")
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	// 삭제와 같은 경계 검사를 거쳐 Content 밖이나 링크 너머의 이름을 바꾸지 않는다.
	std::filesystem::path source;
	const bool resolved = isFolder ? ResolveDirectory(relativePath, source, outError) : ResolveFile(relativePath, source, outError);
	if (!resolved) { return false; }

	const std::u8string oldFileNameUtf8 = source.filename().generic_u8string();
	const std::string oldFileName(oldFileNameUtf8.begin(), oldFileNameUtf8.end());

	std::string newFileName(newName);
	if (!isFolder) { newFileName += GetFixedExtension(oldFileName); }

	const std::u8string newFileNameUtf8(newFileName.begin(), newFileName.end());
	const std::filesystem::path target = source.parent_path() / std::filesystem::path(newFileNameUtf8);

	// Windows는 대소문자만 다른 이름도 같은 항목으로 찾는다. 자기 자신이면 대소문자만 바꾸는 것이므로 허용한다.
	const bool exists = std::filesystem::exists(target, outError);
	if (outError) { return false; }
	if (exists)
	{
		const bool isSame = std::filesystem::equivalent(source, target, outError);
		if (outError) { return false; }
		if (!isSame)
		{
			outError = std::make_error_code(std::errc::file_exists);
			return false;
		}
	}

	std::filesystem::rename(source, target, outError);
	if (outError) { return false; }

	// 부모 폴더는 그대로이므로 저장소 기준 경로의 마지막 구간만 바꾼다.
	const std::size_t slash = relativePath.find_last_of('/');
	const std::string newRelativePath = std::string(relativePath.substr(0, slash + 1)) + newFileName;

	if (isFolder) { MoveFolderColors(oldKey, MakeFolderKey(newRelativePath)); }

	// 이름은 이미 바뀌었으므로 새로고침이나 선택 실패는 로그만 남기고 성공으로 본다.
	std::error_code refreshError;
	if (!Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", std::format("Could not refresh after renaming: {}", newRelativePath));
		return true;
	}

	if (!isFolder)
	{
		std::error_code selectError;
		SelectFile(newRelativePath, selectError);
	}

	return true;
}

bool ContentBrowserPanel::MoveEntry(std::string_view relativePath, std::string_view targetDirectory, std::error_code& outError)
{
	const std::string oldKey = MakeFolderKey(relativePath);

	// ResolveDirectory는 Content 루트도 허용하므로 루트 자체는 여기서 막는다.
	if (oldKey == "game/content" || oldKey == "engine/content")
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	// 끌기 데이터에는 경로만 있으므로 폴더인지는 디스크에서 확인한다.
	const std::u8string pathUtf8(relativePath.begin(), relativePath.end());
	const bool isFolder = std::filesystem::is_directory(rootDirectory / std::filesystem::path(pathUtf8), outError);
	if (outError) { return false; }

	// 삭제와 같은 경계 검사를 거쳐 Content 밖이나 링크 너머로 옮기거나 그곳의 항목을 옮기지 않는다.
	std::filesystem::path source;
	const bool resolved = isFolder ? ResolveDirectory(relativePath, source, outError) : ResolveFile(relativePath, source, outError);
	if (!resolved) { return false; }

	std::filesystem::path targetPath;
	if (!ResolveDirectory(targetDirectory, targetPath, outError)) { return false; }

	// 이미 그 폴더에 있는 항목과, 자기 자신이나 자기 안으로 옮기는 폴더는 거절한다.
	const bool isSameOrInside = IsSameOrInside(targetPath, source, outError);
	if (outError) { return false; }
	if (isSameOrInside)
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	// 덮어쓰면 대상 폴더의 기존 항목을 잃으므로 거절한다.
	const std::filesystem::path target = targetPath / source.filename();
	const bool exists = std::filesystem::exists(target, outError);
	if (outError) { return false; }
	if (exists)
	{
		outError = std::make_error_code(std::errc::file_exists);
		return false;
	}

	std::filesystem::rename(source, target, outError);
	if (outError) { return false; }

	const std::u8string fileNameUtf8 = source.filename().generic_u8string();
	const std::string newRelativePath = MakeFolderKey(targetDirectory) + "/" + std::string(fileNameUtf8.begin(), fileNameUtf8.end());

	if (isFolder) { MoveFolderColors(oldKey, MakeFolderKey(newRelativePath)); }

	// 항목은 이미 옮겨졌으므로 새로고침 실패는 로그만 남기고 성공으로 본다. Refresh가 현재 폴더를 벗어난 파일의 선택도 해제한다.
	std::error_code refreshError;
	if (!Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "ContentBrowser", std::format("Could not refresh after moving: {}", newRelativePath));
	}

	return true;
}

void ContentBrowserPanel::MoveFolderColors(const std::string& oldKey, const std::string& newKey)
{
	// 순회 중에 표를 고치지 않도록 옮길 것을 먼저 모은다.
	const std::string childPrefix = oldKey + "/";
	std::vector<std::pair<std::string, std::uint32_t>> moved;
	for (const auto& [key, color] : folderColors)
	{
		if (key == oldKey || key.starts_with(childPrefix)) { moved.emplace_back(key, color); }
	}

	// 옛 키 뒤에 붙은 나머지 경로를 새 키 뒤에 그대로 붙인다.
	for (const auto& [key, color] : moved)
	{
		folderColors.erase(key);
		folderColors[newKey + key.substr(oldKey.size())] = color;
	}

	if (!moved.empty()) { SaveFolderColors(); }
}

void ContentBrowserPanel::AcceptEntryDrop(std::string_view targetDirectory)
{
	// 옮길 수 없는 폴더는 강조도 하지 않도록 놓기 전에 끌고 있는 경로를 본다.
	const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
	if (dragged == nullptr || (!dragged->IsDataType(PrefabDragPayloadType) && !dragged->IsDataType(ContentEntryDragPayloadType))) { return; }

	const std::string source(static_cast<const char*>(dragged->Data), static_cast<std::size_t>(dragged->DataSize));
	const std::string sourceKey = MakeFolderKey(source);
	const std::string targetKey = MakeFolderKey(targetDirectory);
	const std::string parentKey = sourceKey.substr(0, sourceKey.find_last_of('/'));

	// 이미 그 폴더에 있거나, 자기 자신이거나, 자기 안의 폴더면 받지 않는다.
	if (targetKey == parentKey || targetKey == sourceKey || targetKey.starts_with(sourceKey + "/")) { return; }

	if (!ImGui::BeginDragDropTarget()) { return; }

	for (const char* payloadType : { PrefabDragPayloadType, ContentEntryDragPayloadType })
	{
		if (ImGui::AcceptDragDropPayload(payloadType) != nullptr)
		{
			movePopupRequest = PendingMove{ source, std::string(targetDirectory) };
		}
	}

	ImGui::EndDragDropTarget();
}

std::error_code ContentBrowserPanel::DrawMovePopup()
{
	std::error_code error;

	if (movePopupRequest)
	{
		pendingMove = *std::exchange(movePopupRequest, std::nullopt);
		ImGui::OpenPopup(MovePopupTitle);
	}

	if (!ImGui::BeginPopupModal(MovePopupTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return error; }

	const std::string fileName = pendingMove.source.substr(pendingMove.source.find_last_of('/') + 1);
	const std::string newRelativePath = pendingMove.targetDirectory + "/" + fileName;

	ImGui::TextUnformatted(pendingMove.source.c_str());
	ImGui::Text("-> %s", newRelativePath.c_str());

	// 미리 보기용 검사다. 실제로 옮길 때 MoveEntry가 경로 경계와 함께 다시 검사한다.
	const char* problem = nullptr;
	const std::u8string pathUtf8(newRelativePath.begin(), newRelativePath.end());
	std::error_code existsError;
	if (std::filesystem::exists(rootDirectory / std::filesystem::path(pathUtf8), existsError)) { problem = "대상 폴더에 같은 이름의 항목이 이미 있습니다."; }
	else if (existsError) { problem = "같은 이름의 항목이 있는지 확인할 수 없습니다."; }

	if (problem != nullptr) { ImGui::TextDisabled("%s", problem); }
	// 참조는 고치지 않으므로 옮긴 뒤 깨질 수 있음을 미리 알린다.
	ImGui::TextDisabled("이 항목을 쓰는 맵, 프리팹, 재질은 고쳐지지 않습니다.");
	// 열린 맵이 직접 가리키는 에셋은 옛 경로의 파일이 없어 저장이 실패한다.
	ImGui::TextDisabled("열려 있는 맵이 이 항목을 쓰면 맵을 저장하지 못할 수 있습니다. 원래 폴더로 되돌리면 다시 저장됩니다.");
	// glTF는 .bin과 텍스처를 같은 폴더 기준 이름으로 가리킨다.
	if (Paths::MakeAssetKey(fileName).ends_with(".gltf")) { ImGui::TextDisabled("모델이 쓰는 .bin과 텍스처는 함께 옮겨지지 않습니다. 폴더째 옮겨 주세요."); }

	bool shouldClose = false;
	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button("옮기기"))
	{
		MoveEntry(pendingMove.source, pendingMove.targetDirectory, error);
		shouldClose = true;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { shouldClose = true; }

	if (shouldClose)
	{
		pendingMove = PendingMove{};
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();

	return error;
}

std::error_code ContentBrowserPanel::DrawRenamePopup()
{
	std::error_code error;

	if (renamePopupRequest)
	{
		renameTarget = *std::exchange(renamePopupRequest, std::nullopt);

		// 확장자를 뺀 이름 부분만 편집 칸에 넣는다.
		const std::string_view fullName = renameTarget.name;
		const std::string_view extension = renameTarget.type == ContentBrowserEntryType::Folder ? std::string_view() : GetFixedExtension(fullName);
		const std::string_view stem = fullName.substr(0, fullName.size() - extension.size());
		renameNameBuffer = stem;

		ImGui::OpenPopup(RenamePopupTitle);
	}

	if (!ImGui::BeginPopupModal(RenamePopupTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return error; }

	const bool isFolder = renameTarget.type == ContentBrowserEntryType::Folder;
	const std::string_view fullName = renameTarget.name;
	const std::string_view extension = isFolder ? std::string_view() : GetFixedExtension(fullName);
	const std::string_view stem = fullName.substr(0, fullName.size() - extension.size());

	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	// 창이 뜨면 기존 이름 전체가 선택되어 바로 덮어쓸 수 있다.
	const bool enterPressed = ImGui::InputText("##RenameName", &renameNameBuffer, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
	if (!extension.empty())
	{
		// 확장자는 고칠 수 없으므로 입력 칸 옆에 글자로만 보여 준다.
		ImGui::SameLine();
		ImGui::TextUnformatted(extension.data(), extension.data() + extension.size());
	}

	const std::string& name = renameNameBuffer;
	const std::string newFileName = name + std::string(extension);
	const std::string newRelativePath = renameTarget.relativePath.substr(0, renameTarget.relativePath.find_last_of('/') + 1) + newFileName;
	const bool isUnchanged = name == stem;

	// 미리 보기용 검사다. 실제로 바꿀 때 RenameEntry가 경로 경계와 함께 다시 검사한다.
	const char* problem = Paths::FindFileNameProblem(name);
	// 대소문자만 바꾸면 자기 자신이 같은 이름으로 잡히므로 그 경우는 있는지 보지 않는다.
	if (problem == nullptr && Paths::MakeAssetKey(newFileName) != Paths::MakeAssetKey(fullName))
	{
		const std::u8string pathUtf8(newRelativePath.begin(), newRelativePath.end());
		std::error_code existsError;
		if (std::filesystem::exists(rootDirectory / std::filesystem::path(pathUtf8), existsError)) { problem = "같은 이름의 항목이 이미 있습니다."; }
		else if (existsError) { problem = "같은 이름의 항목이 있는지 확인할 수 없습니다."; }
	}

	ImGui::TextDisabled("%s", problem != nullptr ? problem : newRelativePath.c_str());
	// 참조는 고치지 않으므로 바꾼 뒤 깨질 수 있음을 미리 알린다.
	ImGui::TextDisabled("이 항목을 쓰는 맵, 프리팹, 재질은 고쳐지지 않습니다.");
	// 열린 맵이 직접 가리키는 에셋은 옛 경로의 파일이 없어 저장이 실패한다.
	ImGui::TextDisabled("열려 있는 맵이 이 항목을 쓰면 맵을 저장하지 못할 수 있습니다. 이름을 되돌리면 다시 저장됩니다.");

	const bool canRename = problem == nullptr && !isUnchanged;
	bool shouldClose = false;

	ImGui::BeginDisabled(!canRename);
	if (ImGui::Button("바꾸기") || (enterPressed && canRename))
	{
		RenameEntry(renameTarget.relativePath, isFolder, name, error);
		shouldClose = true;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { shouldClose = true; }

	if (shouldClose)
	{
		renameTarget = ContentBrowserEntry{};
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();

	return error;
}

std::error_code ContentBrowserPanel::DrawFolderTree()
{
	std::error_code error;
	std::string requestedDirectory;

	ImGui::TextUnformatted("폴더");
	ImGui::Separator();

	// 표시 이름에도 Content를 포함해 실제 탐색 시작 위치를 명확히 한다.
	DrawFolderNode("Game/Content", "Game/Content", requestedDirectory);
	DrawFolderNode("Engine/Content", "Engine/Content", requestedDirectory);

	// 이동 시 캐시가 교체될 수 있으므로 두 트리의 순회가 끝난 뒤 처리한다.
	if (!requestedDirectory.empty())
	{
		NavigateTo(requestedDirectory, error, true);
	}

	return error;
}

bool ContentBrowserPanel::ResolveDirectory(std::string_view relativePath, std::filesystem::path& outDirectory, std::error_code& outError) const
{
	if (rootDirectory.empty())
	{
		outError = std::make_error_code(std::errc::operation_not_permitted);
		return false;
	}

	// Windows의 시스템 코드 페이지 대신 UTF-8로 해석하도록 char8_t 문자열을 사용한다.
	const std::u8string pathUtf8(relativePath.begin(), relativePath.end());
	const std::filesystem::path requestedPath(pathUtf8);

	// 호출자가 저장소 기준 경로 대신 드라이브나 루트를 지정하지 못하게 한다.
	if (requestedPath.empty() || requestedPath.has_root_path())
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	// .과 ..을 정리한 결과를 기준으로 Content 경계를 검사한다.
	const std::filesystem::path normalizedPath = requestedPath.lexically_normal();

	if (!IsContentRelativePath(normalizedPath))
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	const std::filesystem::path root = std::filesystem::canonical(rootDirectory, outError);
	if (outError) { return false; }

	// 실제 경로를 해석하기 전에 중간 폴더를 포함한 링크와 junction을 거부한다.
	if (!CheckNoReparsePoints(root, normalizedPath, outError))
	{
		return false;
	}

	const std::filesystem::path directory = std::filesystem::canonical(root / normalizedPath, outError);
	if (outError) { return false; }

	// 입력 경로 검사와 별도로, 해석된 실제 경로도 허용 범위인지 확인한다.
	if (!IsInsideContentRoot(root, directory))
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	const bool isDirectory = std::filesystem::is_directory(directory, outError);
	if (outError) { return false; }

	if (!isDirectory)
	{
		outError = std::make_error_code(std::errc::not_a_directory);
		return false;
	}

	// 모든 검사가 성공한 뒤에만 출력값을 바꿔 실패 시 기존 값을 보존한다.
	outDirectory = directory;
	return true;
}

bool ContentBrowserPanel::ReadDirectory(std::string_view relativePath, std::vector<ContentBrowserEntry>& outEntries, std::error_code& outError) const
{
	std::filesystem::path directory;
	if (!ResolveDirectory(relativePath, directory, outError)) { return false; }

	// 조회된 절대 경로에서 저장소 기준 상대 경로를 만들 때 사용한다.
	const std::filesystem::path root = std::filesystem::canonical(rootDirectory, outError);
	if (outError) { return false; }

	std::filesystem::directory_iterator iterator(directory, outError);
	if (outError) { return false; }

	const std::filesystem::directory_iterator end;
	std::vector<ContentBrowserEntry> entries;

	while (iterator != end)
	{
		const std::filesystem::directory_entry& entry = *iterator;
		const DWORD attributes = GetFileAttributesW(entry.path().c_str());

		if (attributes == INVALID_FILE_ATTRIBUTES)
		{
			const DWORD error = GetLastError();
			outError = std::error_code(static_cast<int>(error), std::system_category());
			return false;
		}

		// 항목 자체가 링크나 junction이면 목록에 포함하지 않는다.
		if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
		{
			const bool isDirectory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
			const bool isRegularFile = !isDirectory && entry.is_regular_file(outError);
			if (outError) { return false; }

			if (isDirectory || isRegularFile)
			{
				const std::filesystem::path entryRelativePath = entry.path().lexically_relative(root);
				const std::u8string nameUtf8 = entry.path().filename().generic_u8string();
				const std::u8string relativePathUtf8 = entryRelativePath.generic_u8string();

				ContentBrowserEntry item;
				item.name.assign(nameUtf8.begin(), nameUtf8.end());
				item.relativePath.assign(relativePathUtf8.begin(), relativePathUtf8.end());
				item.type = isDirectory ? ContentBrowserEntryType::Folder : ClassifyFile(entryRelativePath);

				entries.push_back(std::move(item));
			}
		}

		// 다음 항목으로 이동하는 과정에서도 디스크 조회 오류가 발생할 수 있다.
		iterator.increment(outError);
		if (outError) { return false; }
	}

	std::sort(entries.begin(), entries.end(), IsEntryLess);

	// 조회와 정렬이 완료된 결과만 반영해 실패 시 기존 목록을 보존한다.
	outEntries = std::move(entries);
	return true;
}

const ContentBrowserDirectoryCache& ContentBrowserPanel::GetDirectoryEntries(std::string_view relativePath)
{
	std::string key = Paths::MakeAssetKey(relativePath);

	// 끝 구분자 유무만 다른 경로도 같은 캐시를 사용한다.
	if (!key.empty() && key.back() == '/')
	{
		key.pop_back();
	}

	auto cached = directoryCache.find(key);

	if (cached != directoryCache.end())
	{
		return cached->second;
	}

	// 새 항목의 빈 목록과 오류 없는 error를 조회 함수에 전달한다.
	ContentBrowserDirectoryCache cache;

	// 조회 실패 시에도 오류를 보관해 같은 폴더를 반복 조회하지 않는다.
	ReadDirectory(relativePath, cache.entries, cache.error);

	// 저장된 항목의 반복자를 받은 뒤 패널이 소유한 캐시를 반환한다.
	auto inserted = directoryCache.emplace(std::move(key), std::move(cache)).first;
	return inserted->second;
}

bool ContentBrowserPanel::NavigateTo(std::string_view relativePath, std::error_code& outError, bool recordHistory)
{
	// 조회 실패 시 선택을 포함한 기존 탐색 상태를 유지한다.
	std::vector<ContentBrowserEntry> entries;
	if (!ReadDirectory(relativePath, entries, outError)) { return false; }

	// 현재 폴더는 저장소 기준 UTF-8 상대 경로로 보관한다.
	const std::u8string pathUtf8(relativePath.begin(), relativePath.end());
	const std::filesystem::path requestedPath(pathUtf8);
	const std::u8string normalizedUtf8 = requestedPath.lexically_normal().generic_u8string();
	std::string directoryPath(normalizedUtf8.begin(), normalizedUtf8.end());

	std::string key = Paths::MakeAssetKey(directoryPath);

	// 캐시 조회 함수와 동일하게 끝 구분자를 제거한다.
	if (!key.empty() && key.back() == '/')
	{
		key.pop_back();
	}

	std::string currentKey = Paths::MakeAssetKey(currentDirectory);

	// 대소문자와 끝 구분자 차이만으로 다른 폴더로 판단하지 않는다.
	if (!currentKey.empty() && currentKey.back() == '/')
	{
		currentKey.pop_back();
	}

	const bool isDirectoryChanged = currentKey != key;

	// 현재 목록과 트리 캐시가 각각 소유하도록 조회 결과를 복사한다.
	ContentBrowserDirectoryCache cache;
	cache.entries = entries;

	// 기존 실패 결과도 성공한 최신 목록과 오류 없는 상태로 교체한다.
	directoryCache.insert_or_assign(std::move(key), std::move(cache));

	currentDirectory = std::move(directoryPath);
	currentEntries = std::move(entries);

	// 같은 폴더의 새로고침에서는 유지하고, 다른 폴더로 이동하면 해제한다.
	if (isDirectoryChanged)
	{
		selectedFilePath.clear();
		shouldClearThumbnails = true;

		// 콘텐츠 영역을 그릴 때 새 폴더의 첫 줄부터 표시하도록 요청한다.
		resetContentScroll = true;
	}

	// 기록을 요청한 이동만 방문 기록에 반영한다.
	if (recordHistory)
	{
		RecordCurrentDirectory();
	}

	return true;
}

bool ContentBrowserPanel::OpenInitialDirectory(std::error_code& outError)
{
	// Game 조회 실패는 대체 경로를 시도할 수 있도록 지역 오류로 받는다.
	std::error_code gameError;

	// 조회에 성공한 Game 폴더를 최초 방문 기록에 추가한다.
	if (NavigateTo("Game/Content", gameError, true))
	{
		return true;
	}

	// Game 조회가 실패하면 Engine을 시도하고, 성공한 경우에만 기록한다.
	return NavigateTo("Engine/Content", outError, true);
}

bool ContentBrowserPanel::GoUp(std::error_code& outError)
{
	if (currentDirectory.empty())
	{
		outError = std::make_error_code(std::errc::operation_not_permitted);
		return false;
	}

	const std::u8string pathUtf8(currentDirectory.begin(), currentDirectory.end());
	std::filesystem::path directory(pathUtf8);

	// 끝에 구분자가 있더라도 실제 마지막 폴더를 기준으로 부모를 구한다.
	if (!directory.has_filename())
	{
		directory = directory.parent_path();
	}

	const std::filesystem::path parent = directory.parent_path();
	const std::u8string parentUtf8 = parent.generic_u8string();
	const std::string parentPath(parentUtf8.begin(), parentUtf8.end());

	// Content 경계를 검사하고, 상위 폴더 이동 성공 시 방문 기록에 추가한다.
	return NavigateTo(parentPath, outError, true);
}

bool ContentBrowserPanel::CanGoUp() const
{
	if (currentDirectory.empty()) { return false; }

	const std::u8string pathUtf8(currentDirectory.begin(), currentDirectory.end());
	std::filesystem::path directory(pathUtf8);

	// 끝 구분자를 제외한 실제 마지막 폴더를 기준으로 부모를 구한다.
	if (!directory.has_filename())
	{
		directory = directory.parent_path();
	}

	const std::filesystem::path parent = directory.parent_path();

	// 부모 경로도 두 Content 루트 중 하나에 속해야 한다.
	return IsContentRelativePath(parent);
}

bool ContentBrowserPanel::CanGoBack() const
{
	return !history.empty() && historyIndex > 0;
}

bool ContentBrowserPanel::GoBack(std::error_code& outError)
{
	if (!CanGoBack())
	{
		outError = std::make_error_code(std::errc::operation_not_permitted);
		return false;
	}

	const std::size_t previousIndex = historyIndex - 1;

	// 기록을 추가하지 않고 이전 경로를 다시 조회한다.
	if (!NavigateTo(history[previousIndex], outError, false))
	{
		return false;
	}

	// 실제 이동이 성공한 뒤에만 현재 기록 위치를 변경한다.
	historyIndex = previousIndex;
	return true;
}

bool ContentBrowserPanel::GoForward(std::error_code& outError)
{
	// 다음 기록이 있는지 확인한 뒤에만 인덱스를 계산한다.
	if (!CanGoForward())
	{
		outError = std::make_error_code(std::errc::operation_not_permitted);
		return false;
	}

	const std::size_t nextIndex = historyIndex + 1;

	// 기록을 추가하지 않고 다음 경로를 다시 조회한다.
	if (!NavigateTo(history[nextIndex], outError, false))
	{
		return false;
	}

	// 실제 이동이 성공한 뒤에만 현재 기록 위치를 변경한다.
	historyIndex = nextIndex;
	return true;
}

bool ContentBrowserPanel::CanGoForward() const
{
	// 빈 기록에서는 size() - 1을 계산하지 않는다.
	return !history.empty() && historyIndex < history.size() - 1;
}

void ContentBrowserPanel::RecordCurrentDirectory()
{
	if (currentDirectory.empty()) { return; }

	std::string currentKey = Paths::MakeAssetKey(currentDirectory);

	// 끝 구분자 유무만 다른 경로도 같은 폴더로 비교한다.
	if (currentKey.back() == '/')
	{
		currentKey.pop_back();
	}

	if (!history.empty())
	{
		std::string recordedKey = Paths::MakeAssetKey(history[historyIndex]);

		if (recordedKey.back() == '/')
		{
			recordedKey.pop_back();
		}

		// 새로고침이나 같은 폴더 선택으로 연속된 중복 기록을 만들지 않는다.
		if (currentKey == recordedKey) { return; }

		// 현재 기록까지만 남겨 기존 앞으로 가기 경로를 제거한다.
		history.resize(historyIndex + 1);
	}

	history.push_back(currentDirectory);
	historyIndex = history.size() - 1;
}

bool ContentBrowserPanel::ResolveFile(std::string_view relativePath, std::filesystem::path& outFile, std::error_code& outError) const
{
	// 검색 결과는 하위 폴더에서도 오므로 현재 폴더가 아니라 파일 자신의 부모 폴더를 검사한다.
	const std::u8string pathUtf8(relativePath.begin(), relativePath.end());
	const std::filesystem::path requestedPath(pathUtf8);
	const std::u8string parentUtf8 = requestedPath.parent_path().generic_u8string();
	const std::string parent(parentUtf8.begin(), parentUtf8.end());

	std::filesystem::path directory;
	if (!ResolveDirectory(parent, directory, outError)) { return false; }

	std::filesystem::path filePath = directory / requestedPath.filename();
	const DWORD attributes = GetFileAttributesW(filePath.c_str());

	if (attributes == INVALID_FILE_ATTRIBUTES)
	{
		const DWORD error = GetLastError();
		outError = std::error_code(static_cast<int>(error), std::system_category());
		return false;
	}

	// 목록 조회 이후 파일이 링크로 교체되었을 수도 있으므로 다시 확인한다.
	if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
	{
		outError = std::make_error_code(std::errc::permission_denied);
		return false;
	}

	const bool isRegularFile = std::filesystem::is_regular_file(filePath, outError);
	if (outError) { return false; }

	if (!isRegularFile)
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	outFile = std::move(filePath);
	return true;
}

bool ContentBrowserPanel::SelectFile(std::string_view relativePath, std::error_code& outError)
{
	// 현재 폴더 아래의 파일만 선택한다. 검색 결과는 하위 폴더에서도 온다.
	std::string directoryKey = Paths::MakeAssetKey(currentDirectory);
	if (directoryKey.empty() || directoryKey.back() != '/') { directoryKey += '/'; }

	if (!Paths::MakeAssetKey(relativePath).starts_with(directoryKey))
	{
		outError = std::make_error_code(std::errc::invalid_argument);
		return false;
	}

	// 실제 파일, 링크 여부와 Content 밖 경로는 ResolveFile이 검사한다.
	std::filesystem::path filePath;
	if (!ResolveFile(relativePath, filePath, outError)) { return false; }

	selectedFilePath = relativePath;
	return true;
}

void ContentBrowserPanel::ValidateSelection()
{
	if (selectedFilePath.empty()) { return; }

	std::error_code error;

	// 기존 선택 함수를 재사용해 현재 폴더 소속, 부모 경로와 실제 파일을 검사한다.
	if (!SelectFile(selectedFilePath, error))
	{
		selectedFilePath.clear();
	}
}
