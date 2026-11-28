#include "LevelFile.h"

#include "Core/Log.h"
#include "ObjectID.h"
#include "SnapshotJson.h"

#include "rapidjson/document.h"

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

bool SaveLevelFile(const std::filesystem::path& path, const SceneSnapshot& snapshot, AssetManager& assets)
{
	const std::string context = PathToText(path);

	// JSON 트리를 먼저 모두 만든다. 에셋 참조를 저장할 수 없으면 파일을 건드리기 전에 실패한다.
	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Document::AllocatorType& allocator = document.GetAllocator();
	rapidjson::Value activeCamera;
	if (snapshot.activeCameraObjectID.IsValid())
	{
		const std::string cameraText = snapshot.activeCameraObjectID.ToString();
		activeCamera.SetString(cameraText.c_str(), static_cast<rapidjson::SizeType>(cameraText.size()), allocator);
	}
	document.AddMember("activeCamera", activeCamera, allocator);
	rapidjson::Value objects;
	if (!WriteGameObjects(snapshot.objects, assets, allocator, objects, context)) { return false; }
	document.AddMember("objects", objects, allocator);

	return WriteJsonFile(path, document, context);
}

std::optional<SceneSnapshot> LoadLevelFile(const std::filesystem::path& path, AssetManager& assets)
{
	const std::string context = PathToText(path);
	rapidjson::Document document;
	if (!ReadJsonFile(path, document, context)) { return std::nullopt; }

	// 맨 위는 activeCamera와 objects 두 항목만 있어야 한다. 항목이 둘이고 둘 다 찾으면 다른 이름은 끼어 있을 수 없다.
	// 형식 번호는 두지 않는다. Prefab 파일과 같이 구조가 바뀌면 옛 파일은 이 검사로 실패하고, 파일을 한꺼번에 다시 저장해 맞춘다.
	if (!document.IsObject() || document.MemberCount() != 2)
	{
		LogLevelFileError(context, "top level must be an object with only activeCamera and objects");
		return std::nullopt;
	}
	const auto cameraJson = document.FindMember("activeCamera");
	const auto objectsJson = document.FindMember("objects");
	if (cameraJson == document.MemberEnd() || objectsJson == document.MemberEnd())
	{
		LogLevelFileError(context, "top level must have activeCamera and objects");
		return std::nullopt;
	}

	// null이면 활성 카메라가 없으므로 무효 ID로 둔다.
	SceneSnapshot snapshot;
	if (!cameraJson->value.IsNull())
	{
		const std::optional<ObjectID> cameraObjectID = cameraJson->value.IsString() ? ObjectID::Parse(std::string_view(cameraJson->value.GetString(), cameraJson->value.GetStringLength())) : std::nullopt;
		if (!cameraObjectID.has_value())
		{
			LogLevelFileError(context, "activeCamera must be null or a valid ObjectID string");
			return std::nullopt;
		}
		snapshot.activeCameraObjectID = *cameraObjectID;
	}

	std::optional<std::vector<GameObjectSnapshot>> objects = ReadGameObjects(objectsJson->value, assets, context);
	if (!objects.has_value()) { return std::nullopt; }
	snapshot.objects = std::move(*objects);
	return snapshot;
}
