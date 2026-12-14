#pragma once

#include <cstdint>

class AssetPreviewViewport;
class PreviewScene;
class SubViewport;

/**
 * 지금 ImGui 커서 자리에 width x height(픽셀)로 렌더 타깃을 준비하고 이미지를 그린다.
 * 이미지 자리에 보이지 않는 버튼(id)을 두므로, true면 그 버튼이 마지막 항목이라 IsItemActive 등으로 입력을 읽을 수 있다.
 * 준비하지 못하면 안내 문구를 쓰고 false다. 텍스처가 아직 없으면 아무것도 그리지 않고 false다.
 */
bool DrawSubViewportImage(SubViewport& viewport, std::uint32_t width, std::uint32_t height, const char* id);

/** DrawSubViewportImage로 그린 뒤, 왼쪽 버튼 끌기는 Orbit으로, 휠은 Zoom으로 넘긴다. 크기가 1픽셀보다 작으면 아무것도 하지 않는다. */
void DrawAssetPreviewImage(AssetPreviewViewport& viewport, float width, float height);

/**
 * 지금 창의 남은 너비 중 절반을 차지하는 미리보기 칸에 배경 선택 줄(scene의 하늘, viewport의 배경 색)과
 * DrawAssetPreviewImage를 그리고, 같은 줄의 오른쪽으로 커서를 옮긴다. 부르는 쪽은 이어서 자기 칸(BeginChild)을 연다.
 */
void DrawAssetPreviewPane(PreviewScene& scene, AssetPreviewViewport& viewport);
