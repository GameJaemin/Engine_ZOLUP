#pragma once

#include <filesystem>
#include <optional>
#include <vector>

class GameObject;
class World;

/**
 * path(절대 경로)의 Level 파일을 읽어(LoadLevelFile) 인스턴스를 펼친 뒤(ExpandPrefabInstances) 비어 있는 world에 복원한다(RestoreWorld).
 * 객체는 파일에 적힌 ObjectID로 등록되고, 파일의 activeCamera가 있으면 활성 카메라로 지정한다.
 * 성공하면 부모가 없는 객체(루트)를 등록 순서대로 빌려준다. 빈 맵은 빈 목록을 반환한다. 포인터는 각 객체가 삭제되기 전까지 유효하다.
 * 실패하면 로그를 남기고 world를 빈 상태로 되돌린 뒤 nullopt를 반환한다. 월드 갱신 중에는 호출하지 않는다.
 */
[[nodiscard]] std::optional<std::vector<GameObject*>> LoadLevel(const std::filesystem::path& path, World& world);

/**
 * world를 찍어(CaptureWorld) 인스턴스를 접은 뒤(CollapsePrefabInstances) path(절대 경로)에 Level 파일로 저장한다(SaveLevelFile).
 * 찍기, 접기, 쓰기 중 하나라도 실패하면 로그를 남기고 false를 반환하며, 기존 파일은 그대로다.
 */
bool SaveLevel(const std::filesystem::path& path, const World& world);
