#pragma once

#include "Core/Math/Vector3.h"
#include "Renderer/Material.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

/**
 * 재질 파일(.material.json)에 적힌 값이다. 비어 있는 항목은 base 재질의 값(base가 없으면 MaterialParameters 기본값)을 쓴다.
 * 셰이딩 모델이 쓰지 않는 항목은 적을 수 없다(FindValueUnusedByShadingModel).
 */
struct MaterialFileDefinition
{
	// 값을 복사해 올 재질의 경로다.
	std::optional<std::string> basePath;
	// 저장소 루트 기준 텍스처 경로다. 형식은 칸마다 정해져 있다(색과 발광은 sRGB, 노멀과 ORM은 UNorm).
	std::optional<std::string> baseColorTexturePath;
	std::optional<std::string> normalTexturePath;
	std::optional<std::string> ormTexturePath;
	std::optional<std::string> emissiveTexturePath;
	// DefaultLit, Toon: 발광 텍스처에 곱하는 0 이상의 선형 배율이다. 텍스처만 적고 이 값을 비우면 base 값(base가 없으면 0)이라 빛나지 않는다.
	std::optional<float> emissiveStrength;
	// 저장소 루트 기준 픽셀 셰이더(.hlsl) 경로다.
	std::optional<std::string> pixelShaderPath;
	// 성분마다 0부터 1까지의 선형 RGB다.
	std::optional<Vector3> baseColor;
	std::optional<MaterialAlphaMode> alphaMode;
	// 아래 세 값은 0부터 1까지다.
	std::optional<float> baseColorAlpha;
	std::optional<float> roughness;
	std::optional<float> metallic;
	// 비어 있으면 DefaultLit이다. 모델 재질(base)은 항상 DefaultLit이라 Fur와 Toon은 이 항목으로만 정한다.
	std::optional<MaterialShadingModel> shadingModel;
	// Fur: 저장소 루트 기준 털 마스크 텍스처 경로다. 선형(UNorm)으로 읽는다.
	std::optional<std::string> furMaskTexturePath;
	// Fur: 털 값이다. 파일의 "fur" 객체에서 빠진 항목은 FurMaterialParameters 기본값이며, 쓸 때는 모든 항목을 쓴다.
	std::optional<FurMaterialParameters> fur;
	// Fur, Toon: 툰 명암 값이다. 파일의 "toon" 객체에서 빠진 항목은 ToonShadeParameters 기본값이며, 쓸 때는 모든 항목을 쓴다.
	std::optional<ToonShadeParameters> toon;
};

/** definition의 셰이딩 모델이 쓰지 않는데 값이 있는 첫 항목의 파일 이름을, 없으면 nullopt를 반환한다. */
std::optional<std::string_view> FindValueUnusedByShadingModel(const MaterialFileDefinition& definition);

/** definition의 셰이딩 모델이 쓰지 않는 항목을 모두 비운다. 셰이딩 모델을 바꾼 뒤 저장하기 전에 부른다. */
void RemoveValuesUnusedByShadingModel(MaterialFileDefinition& definition);

/**
 * 절대 경로의 재질 파일을 읽고 검사한다. 에셋은 불러오지 않는다.
 * 모르는 항목, 같은 항목의 반복, 타입이나 범위가 틀린 값이 있으면 로그를 남기고 outDefinition을 유지한 채 false를 반환한다.
 */
bool ReadMaterialFileDefinition(const std::filesystem::path& absolutePath, MaterialFileDefinition& outDefinition);

/**
 * definition에서 값이 있는 항목만 절대 경로의 재질 파일로 쓴다. 항목 이름은 ReadMaterialFileDefinition과 같다.
 * 셰이딩 모델이 쓰지 않는 값이나 범위 밖 털 값, 툰 값이 있으면 읽기에서 거부되므로 쓰지 않고 로그를 남긴 뒤 false를 반환한다.
 * 쓰지 못하면 로그를 남기고 false를 반환하며 기존 파일은 그대로다.
 */
bool WriteMaterialFileDefinition(const std::filesystem::path& absolutePath, const MaterialFileDefinition& definition);
