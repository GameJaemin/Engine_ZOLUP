#pragma once

#include "Reflection/TypeRegistry.h"
#include "SceneSnapshot.h"

#include "rapidjson/document.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class AssetManager;

/**
 * value를 JSON 값으로 바꿔 outJson에 담는다. 에셋 참조는 경로 정보로, 컴포넌트 참조는 대상 객체 ID로 적고, 가리키지 않으면 null이다.
 * 에셋 참조를 저장할 수 없으면 context와 이유를 로그로 남기고 false를 반환한다.
 */
bool WriteFieldValue(const FieldValue& value, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& outJson, std::string_view context);

/**
 * json을 valuePrototype과 같은 종류로 읽는다. valuePrototype이 목록이면 원소를 elementPrototype으로 읽는다. 둘 다 등록부 속성의 견본을 넘긴다.
 * 종류나 길이가 맞지 않거나, 유한하지 않은 수이거나, 에셋을 얻지 못하면 context와 이유를 로그로 남기고 nullopt를 반환한다.
 */
std::optional<FieldValue> ReadFieldValue(const rapidjson::Value& json, const FieldValue& valuePrototype, const std::optional<FieldScalar>& elementPrototype, AssetManager& assets, std::string_view context);

/**
 * objects를 JSON 배열로 쓴다. 객체마다 id, name, 폴더가 있으면 folder, 자식이 있으면 children, components를 적고, 속성은 담긴 순서대로 적는다.
 * Prefab 인스턴스 항목은 components 대신 prefab(원본 경로)과 transform(배치)을 적고, 원본과 다른 값이 있으면 overrides를 더한다.
 * 안쪽 객체의 이름이나 활성 값이 원본과 다르면 objectOverrides(target, targetName, 바뀐 name이나 active)를 더한다.
 * 지운 원본 객체가 있으면 removedObjects(target, targetName)를, 뗀 원본 컴포넌트가 있으면 removedComponents(target, targetName, type)를, 원본에 없던 컴포넌트가 있으면 addedComponents(target, targetName, type, fields)를 더한다.
 * 안쪽 객체 아래에 붙인 객체가 있으면 addedObjects(target, targetName, children)를 더한다.
 * 에셋 참조를 저장할 수 없으면 context와 이유를 로그로 남기고 false를 반환한다.
 */
bool WriteGameObjects(const std::vector<GameObjectSnapshot>& objects, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& outJson, std::string_view context);

/**
 * JSON 배열을 객체 목록으로 읽는다. 컴포넌트 타입과 속성은 등록부 이름으로 찾는다.
 * prefab이 있는 항목은 Prefab 인스턴스로 읽어 prefabInstance에 담으며, 원본 Prefab은 여기서 펼치지 않는다.
 * overrides의 모르는 컴포넌트 타입이나 속성은 경고 후 그 항목만 건너뛴다. addedComponents의 모르는 컴포넌트 타입은 일반 컴포넌트처럼 실패한다.
 * 모르는 속성과 저장 제외 속성은 경고를 남기고 건너뛰며, 파일에 없는 속성은 새로 만든 컴포넌트의 값(MakeDefaultComponentSnapshot)으로 채운다.
 * 모양이 틀리거나, ID를 읽을 수 없거나, 같은 ID가 두 번 나오거나, 모르는 컴포넌트 타입이거나, 한 객체에 같은 컴포넌트 타입이나 같은 속성이 두 번 나오거나,
 * 값을 읽지 못하면 로그를 남기고 nullopt를 반환한다. 목록 밖을 가리키는 자식이나 참조는 여기서 검사하지 않고 복원(RestoreGameObjects)이 거절한다.
 */
std::optional<std::vector<GameObjectSnapshot>> ReadGameObjects(const rapidjson::Value& json, AssetManager& assets, std::string_view context);

/** path를 로그와 context에 적을 UTF-8 글자로 바꾼다. 구분자는 /다. */
std::string PathToText(const std::filesystem::path& path);

/** float를 JSON에 적을 double로 바꾼다. 그대로 바꾸면 0.1f가 0.10000000149011612처럼 길게 적히므로 짧은 10진수 값을 돌려준다. */
double ToJsonNumber(float value);

/**
 * document를 path(절대 경로)에 탭 들여쓰기, 수 배열 한 줄, UTF-8, CRLF와 끝 줄바꿈으로 쓴다.
 * 쓰지 못하면 context와 이유를 로그로 남기고 false를 반환하며 기존 파일은 그대로다.
 */
bool WriteJsonFile(const std::filesystem::path& path, const rapidjson::Document& document, std::string_view context);

/**
 * path(절대 경로)의 JSON 파일을 outDocument로 읽는다.
 * 읽지 못하거나, 비어 있거나, NUL 문자가 있거나, UTF-8이 아니거나, JSON이 아니면 context와 이유를 로그로 남기고 false를 반환한다.
 */
bool ReadJsonFile(const std::filesystem::path& path, rapidjson::Document& outDocument, std::string_view context);
