#pragma once

class AssetReference;

/**
 * 에셋 참조 칸을 버튼으로 그리고, 누르면 고를 수 있는 에셋 목록 팝업을 연다. 고르면 edited를 바꾸고 true를 반환한다.
 * 지금은 StaticMesh와 TextureCube(.hdr)를 고를 수 있고 다른 타입은 지정 여부만 읽기 전용으로 보여 준다.
 * 팝업 ID가 행마다 섞이지 않게 호출하는 쪽이 PushID로 구분한다.
 */
bool PickAsset(AssetReference& edited);
