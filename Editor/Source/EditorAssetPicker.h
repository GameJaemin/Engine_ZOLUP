#pragma once

#include <optional>
#include <string>
#include <string_view>

class AssetReference;
class Texture2D;

/**
 * 에셋 참조 칸을 버튼으로 그리고, 누르면 고를 수 있는 에셋 목록 팝업을 연다. 고르면 edited를 바꾸고 true를 반환한다.
 * 지금은 StaticMesh, TextureCube(.hdr), AudioClip(.wav), ParticleEffect, Material(재질 파일 또는 glTF 재질), Texture2D(.png, sRGB), Font(.ttf, .otf),
 * WidgetTree(.widget.json), Sequence(.sequence.json)와 Sprite(아틀라스 칸 또는 .png 전체)를 고를 수 있고
 * 다른 타입은 지정 여부만 읽기 전용으로 보여 준다.
 * Missing 참조는 붉은 글자로 "Missing: 경로"를 보여 준다.
 * 팝업 ID가 행마다 섞이지 않게 호출하는 쪽이 PushID로 구분한다.
 */
bool PickAsset(AssetReference& edited);

/**
 * 재질 파일의 base 칸을 버튼으로 그리고, 팝업에서 glTF 재질이나 "없음"을 고르면 outPath에 담고 true를 반환한다.
 * outPath가 비어 있으면 base를 빼서 기본값을 쓴다는 뜻이다. 재질 파일은 base로 고를 수 없어 목록에 없다.
 */
bool PickBaseMaterial(std::string_view currentPath, std::optional<std::string>& outPath);

/**
 * 텍스처 칸을 버튼으로 그리고, 팝업에서 PNG를 고르거나 noneLabel 항목을 고르면 outPath에 담고 true를 반환한다.
 * noneLabel을 고르면 outPath는 비어 있으며, 그 뜻(재질의 base 텍스처, 파티클의 둥근 점 등)은 호출하는 쪽이 정한다. 텍스처는 불러오지 않는다.
 * 팝업 ID가 칸마다 섞이지 않게 호출하는 쪽이 PushID로 구분한다.
 */
bool PickTextureFile(const Texture2D* current, const char* noneLabel, std::optional<std::string>& outPath);
