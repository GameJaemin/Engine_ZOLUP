#include "Texture/SpriteAtlas.h"

#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Scene/SnapshotJson.h"
#include "Texture/Sprite.h"
#include "Texture/Texture2D.h"

#include "rapidjson/document.h"
#include "rapidjson/error/en.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
	void LogFailure(std::string_view pathText, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "SpriteAtlas", std::format("{}: {}", pathText, reason));
	}
}

SpriteAtlas::SpriteAtlas(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

bool ReadSpriteAtlasFile(const std::filesystem::path& absolutePath, SpriteAtlasSettings& outSettings)
{
	const std::string pathText = PathToText(absolutePath);

	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(absolutePath, bytes))
	{
		LogFailure(pathText, "could not read sprite atlas file");
		return false;
	}

	// RapidJSON이 원시 NUL 바이트를 입력 끝으로 처리할 수 있다.
	if (bytes.empty() || std::ranges::find(bytes, std::byte{ 0 }) != bytes.end())
	{
		LogFailure(pathText, "file is empty or contains a raw NUL byte");
		return false;
	}

	rapidjson::Document document;
	document.Parse<rapidjson::kParseValidateEncodingFlag>(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	if (document.HasParseError())
	{
		LogFailure(pathText, std::format("invalid JSON at byte {}: {}", document.GetErrorOffset(), rapidjson::GetParseError_En(document.GetParseError())));
		return false;
	}
	if (!document.IsObject())
	{
		LogFailure(pathText, "JSON root must be an object");
		return false;
	}

	// 사람이 고치는 파일이라 오타를 조용히 넘기지 않도록 모르는 항목과 반복은 실패로 둔다.
	SpriteAtlasSettings settings;
	std::unordered_set<std::string_view> seenNames;
	for (const auto& member : document.GetObject())
	{
		const std::string_view name(member.name.GetString(), member.name.GetStringLength());
		const rapidjson::Value& value = member.value;

		if (!seenNames.insert(name).second)
		{
			LogFailure(pathText, std::format("'{}' appears more than once", name));
			return false;
		}

		bool assigned = false;
		if (name == "texture")
		{
			assigned = value.IsString() && value.GetStringLength() > 0;
			if (assigned) { settings.texturePath.assign(value.GetString(), value.GetStringLength()); }
		}
		else if (name == "columns")
		{
			assigned = value.IsInt();
			if (assigned) { settings.columns = value.GetInt(); }
		}
		else if (name == "rows")
		{
			assigned = value.IsInt();
			if (assigned) { settings.rows = value.GetInt(); }
		}
		else
		{
			LogFailure(pathText, std::format("unknown member '{}'", name));
			return false;
		}

		if (!assigned)
		{
			LogFailure(pathText, std::format("'{}' has a value of the wrong type", name));
			return false;
		}
	}

	for (const std::string_view required : { std::string_view("texture"), std::string_view("columns"), std::string_view("rows") })
	{
		if (!seenNames.contains(required))
		{
			LogFailure(pathText, std::format("'{}' is required", required));
			return false;
		}
	}
	if (settings.columns < 1 || settings.rows < 1)
	{
		LogFailure(pathText, "'columns' and 'rows' must be 1 or more");
		return false;
	}

	outSettings = std::move(settings);
	return true;
}
