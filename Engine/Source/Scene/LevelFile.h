#pragma once

// Level 파일 쓰기와 읽기를 담는다. 파일과 SceneSnapshot 사이만 오가며 World에 놓는 일은 하지 않는다.

#include "SceneSnapshot.h"

#include "rapidjson/document.h"

#include <filesystem>
#include <optional>
#include <string_view>

class AssetManager;

/**
 * snapshot을 Level 파일과 같은 모양의 JSON 문서로 만든다. 맨 위 항목과 규칙은 SaveLevelFile과 같다.
 * 성공하면 outDocument를 그 문서로 바꾼다. 에셋 참조를 저장할 수 없으면 context와 이유를 로그로 남기고 false를 반환하며 outDocument는 그대로다.
 */
bool WriteLevelDocument(const SceneSnapshot& snapshot, AssetManager& assets, rapidjson::Document& outDocument, std::string_view context);

/**
 * Level 파일 모양의 JSON 값을 읽는다. 검사와 결과는 LoadLevelFile과 같다(인스턴스는 펼치지 않음).
 * 모양이 틀리거나 객체를 읽지 못하면 context와 이유를 로그로 남기고 nullopt를 반환한다.
 */
std::optional<SceneSnapshot> ReadLevelDocument(const rapidjson::Value& json, AssetManager& assets, std::string_view context);

/**
 * snapshot을 path(절대 경로)에 Level 파일로 저장한다. 맨 위 항목은 activeCamera, folders, objects이며 UTF-8, CRLF, 탭 들여쓰기로 쓴다.
 * activeCamera 키에는 기본 카메라(World::SetDefaultCamera) 객체를 쓰며, 무효면 null이다. 폴더 목록이 비어 있으면 folders는 쓰지 않는다. 에셋 참조를 저장할 수 없거나 파일을 쓰지 못하면 로그를 남기고 false를 반환하며, 기존 파일은 그대로다.
 */
bool SaveLevelFile(const std::filesystem::path& path, const SceneSnapshot& snapshot, AssetManager& assets);

/**
 * path(절대 경로)의 Level 파일을 읽는다. 인스턴스 항목은 펼치지 않고 그대로 담는다(펼치기는 ExpandPrefabInstances).
 * folders는 생략할 수 있으며 생략하면 폴더 목록이 비어 있다.
 * JSON이 아니거나, 맨 위에 activeCamera, folders, objects 외의 항목이 있거나, activeCamera가 null도 ObjectID도 아니거나,
 * folders가 문자열 배열이 아니거나, 객체를 읽지 못하면 로그를 남기고 nullopt를 반환한다.
 * activeCamera가 가리키는 객체와 카메라가 있는지는 검사하지 않는다. 인스턴스 안의 카메라는 펼친 뒤에야 ID가 생기므로 복원(RestoreWorld)이 검사한다.
 */
std::optional<SceneSnapshot> LoadLevelFile(const std::filesystem::path& path, AssetManager& assets);
