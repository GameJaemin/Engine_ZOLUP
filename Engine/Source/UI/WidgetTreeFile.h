#pragma once

#include <filesystem>

class AssetManager;
struct WidgetNodeData;

/**
 * 절대 경로의 UI 파일을 읽어 outRoot에 담는다. 위젯과 슬롯 타입, 필드는 등록부 이름으로 찾는다.
 * 모르는 필드와 저장 제외 필드는 경고 후 건너뛰고, 비어 있지 않은 이름이 겹치면 경고만 남긴다.
 * 파일이나 모양이 틀리거나, 모르는 타입이거나, 만들 수 없는 위젯 타입이거나, 같은 필드가 두 번 나오거나, 값을 읽지 못하면 로그를 남기고 false를 반환한다.
 * 실패하면 outRoot는 바꾸지 않는다.
 */
bool ReadWidgetTreeFile(const std::filesystem::path& absolutePath, AssetManager& assets, WidgetNodeData& outRoot);

/**
 * root를 절대 경로의 UI 파일로 쓴다. 항목 이름은 ReadWidgetTreeFile과 같다.
 * 에셋 참조를 저장할 수 없거나 파일을 쓰지 못하면 로그를 남기고 false를 반환하며 기존 파일은 그대로다.
 */
bool WriteWidgetTreeFile(const std::filesystem::path& absolutePath, const WidgetNodeData& root, AssetManager& assets);
