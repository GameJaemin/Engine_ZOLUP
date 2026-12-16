#pragma once

#include "Animation/AnimationClip.h"
#include "Core/Math/Vector3.h"
#include "GLTFSceneNode.h"
#include "Mesh/Skin.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/Material.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

/**
 * glTF 재질 하나를 엔진에서 쓸 값으로 바꾼 설명이다. 텍스처는 아직 불러오지 않고 이미지 경로만 담는다.
 * 받는 쪽이 이 설명으로 Material을 만든다. 계수의 의미와 범위는 Material과 같으므로 Material이 바뀌면 함께 맞춘다.
 */
struct GLTFModelMaterial
{
	// 색 텍스처 값에 곱할 선형 RGB 계수. 각 성분은 0 이상 1 이하다.
	Vector3 baseColor = { 1.0f, 1.0f, 1.0f };
	// glTF의 BLEND를 Blend로 변환한다. MASK는 현재 Opaque로 처리한다.
	MaterialAlphaMode alphaMode = MaterialAlphaMode::Opaque;
	// Blend에서 색상 텍스처의 알파에 곱하는 선형 계수. 0 이상 1 이하다.
	float baseColorAlpha = 1.0f;
	// 색 텍스처 이미지의 .gltf 폴더 기준 UTF-8 상대 경로. 비어 있으면 색 텍스처가 없다.
	// glTF uri의 퍼센트 인코딩(%20 등)은 풀지 않은 그대로다.
	std::string baseColorImageUri;
	// 접선 공간 노멀 텍스처 이미지의 .gltf 폴더 기준 UTF-8 상대 경로. 비어 있으면 노멀 텍스처가 없다.
	// 퍼센트 인코딩은 baseColorImageUri와 같이 풀지 않은 그대로다.
	std::string normalImageUri;
	// 금속성-거칠기 텍스처 이미지의 .gltf 폴더 기준 UTF-8 상대 경로. 비어 있으면 금속성-거칠기 텍스처가 없다.
	// G는 거칠기, B는 금속성이며 선형 값이다. 퍼센트 인코딩은 baseColorImageUri와 같이 풀지 않은 그대로다.
	std::string metallicRoughnessImageUri;
	// 차폐 텍스처 이미지의 .gltf 폴더 기준 UTF-8 상대 경로. R 채널만 쓰며 선형 값이다.
	// 비어 있으면 차폐 텍스처가 없거나 지원하지 않는 형식이다. 금속성-거칠기 텍스처와 같은 이미지(한 장에 묶은 ORM)일 수 있다.
	// 퍼센트 인코딩은 baseColorImageUri와 같이 풀지 않은 그대로다.
	std::string occlusionImageUri;
	// 발광 이미지의 .gltf 폴더 기준 UTF-8 상대 경로다. 비어 있으면 발광 이미지를 사용하지 않는다.
	std::string emissiveImageUri;
	// 선형 RGB 발광 계수다. 각 성분은 0 이상 1 이하다. 발광 입력이 잘못됐으면 기본값 (0, 0, 0)이다.
	Vector3 emissiveFactor{};
	// 발광 계수에 곱하는 선형 배율이다. 0 이상이며, 1보다 크면 HDR 발광이다. 발광 입력이 잘못됐으면 emissiveFactor가 0이라 쓰이지 않는다.
	float emissiveStrength = 1.0f;
	// 금속성 계수. 0 이상 1 이하다.
	float metallic = 1.0f;
	// 거칠기 계수. 0 이상 1 이하다.
	float roughness = 1.0f;
	// 사람이 보기 위한 이름
	std::string name;
	// 파일 안에서 이 재질을 가리키는 하위 이름이다(Paths::MakeSubAssetNames). 재질끼리 겹치지 않는다.
	std::string subAssetName;
};

/**
 * glTF 파일 하나에서 얻은 메시들과 재질들과 배치표와 애니메이션 클립들과 스킨들이다. 모두 엔진 좌표계(왼손, cm)다.
 * meshes는 glTF meshes 번호, sceneNodes는 glTF nodes 번호와 같은 순서라, 배치표의 mesh 번호로 meshes를 찾는다.
 * materials는 glTF materials 번호 순서이며, meshMaterials의 번호로 찾는다.
 * meshes와 animations의 경로는 비어 있으며, 받는 쪽이 에셋으로 보관할 때 정한다.
 */
struct GLTFModel
{
	std::vector<StaticMesh> meshes;
	// meshes와 같은 순서인 하위 이름이다(Paths::MakeSubAssetNames). 받는 쪽이 메시 경로를 만들 때 쓴다.
	std::vector<std::string> meshSubAssetNames;
	std::vector<GLTFModelMaterial> materials;
	// meshes와 같은 순서다. 원소마다 그 메시의 재질 슬롯 순서인 materials 번호이며, 개수는 그 메시의 슬롯 수다.
	// 비어 있는 값은 glTF 기본 재질을 쓴다는 뜻이다.
	std::vector<std::vector<std::optional<std::size_t>>> meshMaterials;
	std::vector<GLTFSceneNode> sceneNodes;
	// glTF animations 번호 순서다. 각 클립의 node 번호는 sceneNodes 번호와 같다.
	std::vector<AnimationClip> animations;
	// animations와 같은 순서인 하위 이름이다(Paths::MakeSubAssetNames). 받는 쪽이 클립 경로를 만들 때 쓴다.
	std::vector<std::string> animationSubAssetNames;
	// glTF skins 번호 순서다. 각 스킨의 joints는 sceneNodes 번호다.
	std::vector<Skin> skins;
};

/** glTF 파일을 엔진 데이터로 불러온다. */
namespace GLTFLoader
{
	/**
	 * .gltf 파일의 모든 메시, 재질, 배치표, 애니메이션 클립과 스킨을 채운다. 메시마다 첫 프리미티브만 쓰고, 애니메이션은 노드의 이동, 회전, 크기만 읽는다.
	 * 스킨 메시는 JOINTS_0과 WEIGHTS_0만 읽고, 스킨이 붙은 노드는 정점 뼈 번호가 그 스킨의 joints 범위 안인지 확인한다.
	 * 재질은 색, 금속성, 거칠기 계수와 알파 모드, 색, 노멀, 금속성-거칠기, 차폐 텍스처 경로를 읽는다.
	 * BLEND 재질은 색상의 알파 계수도 읽는다. 실패하면 출력값을 유지하고 false를 반환한다.
	 */
	bool LoadModel(const std::filesystem::path& path, GLTFModel& outModel);
}
