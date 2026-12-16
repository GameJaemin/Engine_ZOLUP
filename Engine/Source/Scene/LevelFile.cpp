#include "LevelFile.h"

#include "Core/Log.h"
#include "ObjectID.h"
#include "SnapshotJson.h"

#include "rapidjson/document.h"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	void LogLevelFileError(std::string_view context, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "Level", std::format("{}: {}", context, reason));
	}
}

bool WriteLevelDocument(const SceneSnapshot& snapshot, AssetManager& assets, rapidjson::Document& outDocument, std::string_view context)
{
	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Document::AllocatorType& allocator = document.GetAllocator();
	rapidjson::Value activeCamera;
	if (snapshot.defaultCameraObjectID.IsValid())
	{
		const std::string cameraText = snapshot.defaultCameraObjectID.ToString();
		activeCamera.SetString(cameraText.c_str(), static_cast<rapidjson::SizeType>(cameraText.size()), allocator);
	}
	document.AddMember("activeCamera", activeCamera, allocator);
	// 폴더가 없으면 항목을 쓰지 않는다. 그래서 폴더를 쓰지 않는 맵은 다시 저장해도 파일이 바뀌지 않는다.
	if (!snapshot.folderPaths.empty())
	{
		rapidjson::Value folders(rapidjson::kArrayType);
		for (const std::string& folderPath : snapshot.folderPaths)
		{
			folders.PushBack(rapidjson::Value(folderPath.c_str(), static_cast<rapidjson::SizeType>(folderPath.size()), allocator), allocator);
		}
		document.AddMember("folders", folders, allocator);
	}
	rapidjson::Value objects;
	if (!WriteGameObjects(snapshot.objects, assets, allocator, objects, context)) { return false; }
	document.AddMember("objects", objects, allocator);

	// 끝까지 만든 뒤에만 바꿔, 실패하면 outDocument가 그대로다.
	outDocument.Swap(document);
	return true;
}

std::optional<SceneSnapshot> ReadLevelDocument(const rapidjson::Value& json, AssetManager& assets, std::string_view context)
{
	// 맨 위는 activeCamera와 objects가 꼭 있고 folders는 생략할 수 있다. 찾은 항목 수와 전체 항목 수가 같으면 다른 이름은 끼어 있을 수 없다.
	// 형식 번호는 두지 않는다. Prefab 파일과 같이 구조가 바뀌면 옛 파일은 이 검사로 실패하고, 파일을 한꺼번에 다시 저장해 맞춘다.
	if (!json.IsObject())
	{
		LogLevelFileError(context, "top level must be an object");
		return std::nullopt;
	}
	const auto cameraJson = json.FindMember("activeCamera");
	const auto foldersJson = json.FindMember("folders");
	const auto objectsJson = json.FindMember("objects");
	const bool hasFolders = foldersJson != json.MemberEnd();
	const rapidjson::SizeType expectedMemberCount = hasFolders ? 3u : 2u;
	if (cameraJson == json.MemberEnd() || objectsJson == json.MemberEnd() || json.MemberCount() != expectedMemberCount)
	{
		LogLevelFileError(context, "top level must have activeCamera and objects, may have folders, and nothing else");
		return std::nullopt;
	}

	// null이면 기본 카메라가 없으므로 무효 ID로 둔다.
	SceneSnapshot snapshot;
	if (!cameraJson->value.IsNull())
	{
		const std::optional<ObjectID> cameraObjectID = cameraJson->value.IsString() ? ObjectID::Parse(std::string_view(cameraJson->value.GetString(), cameraJson->value.GetStringLength())) : std::nullopt;
		if (!cameraObjectID.has_value())
		{
			LogLevelFileError(context, "activeCamera must be null or a valid ObjectID string");
			return std::nullopt;
		}
		snapshot.defaultCameraObjectID = *cameraObjectID;
	}

	if (hasFolders)
	{
		const rapidjson::Value& folders = foldersJson->value;
		const bool allStrings = folders.IsArray() && std::all_of(folders.Begin(), folders.End(), [](const rapidjson::Value& folder) { return folder.IsString(); });
		if (!allStrings)
		{
			LogLevelFileError(context, "folders must be an array of strings");
			return std::nullopt;
		}
		for (const rapidjson::Value& folder : folders.GetArray())
		{
			snapshot.folderPaths.emplace_back(folder.GetString(), folder.GetStringLength());
		}
	}

	std::optional<std::vector<GameObjectSnapshot>> objects = ReadGameObjects(objectsJson->value, assets, context);
	if (!objects.has_value()) { return std::nullopt; }
	snapshot.objects = std::move(*objects);
	return snapshot;
}

bool SaveLevelFile(const std::filesystem::path& path, const SceneSnapshot& snapshot, AssetManager& assets)
{
	const std::string context = PathToText(path);

	// 문서를 모두 만든 뒤에 쓴다. 에셋 참조를 저장할 수 없으면 파일을 건드리기 전에 실패한다.
	rapidjson::Document document;
	if (!WriteLevelDocument(snapshot, assets, document, context)) { return false; }
	return WriteJsonFile(path, document, context);
}

std::optional<SceneSnapshot> LoadLevelFile(const std::filesystem::path& path, AssetManager& assets)
{
	const std::string context = PathToText(path);
	rapidjson::Document document;
	if (!ReadJsonFile(path, document, context)) { return std::nullopt; }
	return ReadLevelDocument(document, assets, context);
}
