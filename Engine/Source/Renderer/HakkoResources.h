#pragma once

#include "DataHub_Types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

struct Vector3;
class BakedEnvironment;
class FontAtlasPage;
class StaticMesh;
class Texture2D;
class TextureCube;
class Material;

namespace HakkoResources
{
	/**
	 * DataHub 초기화 후 호출한다. 같은 메시 객체로 등록한 메시를 재사용한다(이름은 경로가 아니라 Asset::GetInstanceID로 만든다).
	 * 등록했거나 이미 있던 메시의 ID를 반환하고, 등록에 실패하면 0이다. 새 메시는 같은 프레임에 렌더러가 업로드 요청을 처리해야 한다.
	 * skinWeights가 있으면 스킨 정점으로 등록하므로, 그리는 쪽은 스킨용 그리기 설정과 뼈 행렬을 함께 넘겨야 한다.
	 * 할당 실패 예외는 전파한다.
	 */
	Hakko::DataHub::MeshID PrepareStaticMesh(const StaticMesh& mesh);

	/**
	 * 이름으로 등록한 메시의 해제를 요청한다. 엔진의 메시 해제는 모두 이 함수로 한다.
	 * Hakko는 몇 프레임 뒤 Render 안에서 해제하며, 그때 다른 메시를 빈자리로 옮겨 그 메시의 ID가 바뀔 수 있다. 없는 이름이면 false다.
	 */
	bool ReleaseMesh(std::wstring_view name);

	/**
	 * 보관한 메시 ID가 맞는지 가리는 번호다. 받을 때의 번호와 같으면 ID가 그대로다.
	 * 메시 ID를 쓰기 전, Render보다 앞에서 부른다. 해제를 요청한 메시가 실제로 사라졌으면 번호를 올린다.
	 */
	std::uint64_t UpdateMeshIdVersion();

	/** mesh의 index번 정점을 렌더러 스킨 정점으로 바꾼다. skinWeights가 없으면 뼈 번호와 가중치는 0이다. index는 정점 수보다 작아야 한다. */
	Hakko::DataHub::VertexSkinned MakeSkinnedVertex(const StaticMesh& mesh, std::size_t index);

	/**
	 * DataHub 초기화 후 메인 스레드의 렌더링 준비 중 재질의 텍스처 조합을 준비한다.
	 * 재질이 nullptr이면 오류용 조합 0을 출력하고 true를 반환한다.
	 * 지정된 텍스처 객체와 슬롯별 기본값을 기준으로 조합을 재사용한다. 같은 칸 구성은 처음 준비한 ID를 이후 호출에서 그대로 쓴다.
	 * 색상, ORM 또는 발광 텍스처가 없으면 흰색을, 노멀 텍스처가 없으면 기본 노멀을 쓴다. 발광 밝기는 재질의 emissiveStrength(emissionScale)가 정한다.
	 * 새 조합은 같은 프레임에 렌더러가 업로드 요청을 처리해야 한다. 성공 시 ID를 출력하며 GPU 준비 완료를 뜻하지는 않는다.
	 * 텍스처 준비나 조합 등록에 실패하면 false를 반환하고 outTexturePropID는 0으로 유지한다.
	 * 할당 실패 예외는 전파한다. 실패 전에 등록한 텍스처는 유지한다.
	 */
	bool PrepareTextureProp(const Material* material, Hakko::DataHub::TexPropID& outTexturePropID);

	/** PrepareTextureProp와 같지만 칸 3에 발광 대신 털 마스크(furMaskTexture)를 넣는다. 털 셸 그리기에만 쓴다. */
	bool PrepareFurTextureProp(const Material* material, Hakko::DataHub::TexPropID& outTexturePropID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 0번 칸에만 texture를 넣은 파티클용 텍스처 조합 ID를 출력한다.
	 * texture가 nullptr이면 0(렌더러의 둥근 점)을 출력하고 true를 반환한다. 같은 텍스처는 등록된 조합을 재사용한다.
	 * ID는 프레임 사이에 저장하지 않는다. 실패하면 false를 반환하고 출력값은 0이다.
	 */
	bool PrepareParticleTextureProp(const Texture2D* texture, Hakko::DataHub::TexPropID& outTexturePropID);

	/** DataHub 초기화 후 메인 스레드에서 호출한다. 저장소 루트 기준 shaderPath의 셰이더 ID를 반환하고, 미등록이면 shaderType으로 등록한다. 실패하면 오류를 기록하고 0을 반환한다. */
	Hakko::DataHub::ShaderID FindOrRegisterShader(const std::string& shaderPath, Hakko::DataHub::ShaderType shaderType);

	/** 이미 등록한 shaderPath의 셰이더 ID를 반환한다. 미등록이거나 경로를 풀 수 없으면 0이며 기록하지 않는다. */
	Hakko::DataHub::ShaderID FindShader(const std::string& shaderPath);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 재질과 정점 종류에 맞는 그리기 설정 ID를 출력한다.
	 * 재질이 nullptr이거나 pixelShaderPath가 비어 있으면 렌더러 기본 설정을 출력한다. 같은 조합은 등록된 ID를 재사용한다.
	 * 성공은 셰이더 컴파일 성공을 뜻하지 않는다. 실패하면 false를 반환하고 출력값은 0이다.
	 */
	bool PrepareMaterialDrawProp(const Material* material, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 언릿 뷰 모드에서 일반 재질 섹션을 그릴 그리기 설정 ID를 출력한다.
	 * isBlended는 재질의 UsesAlphaBlend다. 처음 쓸 때 등록하고 이후 재사용한다. 실패하면 false를 반환하고 출력값은 0이다.
	 */
	bool PrepareUnlitDrawProp(bool isBlended, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. Texture2D를 Hakko 텍스처로 등록하고 현재 ID를 출력한다. 같은 객체는 등록된 ID를 재사용한다.
	 * 텍스처 해제로 ID가 바뀔 수 있으므로 프레임 사이에 저장하지 않는다. 실패하면 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool PrepareTexture2D(const Texture2D& texture, Hakko::DataHub::TexID& outTextureID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 큐브 에셋을 Hakko 큐브 텍스처로 등록하고 현재 ID를 출력한다.
	 * 텍스처 해제로 ID가 바뀔 수 있으므로 프레임 사이에 저장하지 않는다. 실패하면 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool PrepareTextureCube(const TextureCube& cube, Hakko::DataHub::TexID& outTextureID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 구운 반사 큐브와 확산 큐브를 Hakko 큐브 텍스처로 등록하고 현재 ID를 출력한다.
	 * 텍스처 해제로 ID가 바뀔 수 있으므로 프레임 사이에 저장하지 않는다. 실패하면 두 ID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool PrepareBakedEnvironment(const BakedEnvironment& environment, Hakko::DataHub::TexID& outSpecularID, Hakko::DataHub::TexID& outDiffuseID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 모든 방향이 color(선형)인 1x1 큐브를 layer마다 하나 준비해 내용을 color로 덮어쓰고 현재 ID를 출력한다.
	 * 반사와 확산에 같은 텍스처를 쓴다. ID는 프레임 사이에 저장하지 않는다. 실패하면 false이고 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool PrepareUniformEnvironment(const Vector3& color, std::uint8_t layer, Hakko::DataHub::TexID& outTextureID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다.
	 * faces 순서는 +X, -X, +Y, -Y, +Z, -Z다.
	 * 각 Texture2D는 호출이 끝날 때까지 유효해야 한다.
	 * 성공 시 현재 텍스처 ID를 출력한다. 텍스처 해제로 ID가 바뀔 수 있으므로 프레임 사이에 저장하지 않는다.
	 * 실패 시 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 * 할당 실패 예외는 전파한다.
	 */
	bool PrepareSkyboxTexture(const std::array<const Texture2D*, 6>& faces, Hakko::DataHub::TexID& outTextureID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 글리프 아틀라스 장을 동적 Hakko 텍스처로 등록하고 현재 ID를 출력한다.
	 * 처음이면 만들고, 이미 있으면 pixelsChanged일 때만 픽셀 전체를 다시 보낸다. ID는 프레임 사이에 저장하지 않는다.
	 * 실패하면 false이고 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool PrepareFontAtlasPage(const FontAtlasPage& page, bool pixelsChanged, Hakko::DataHub::TexID& outTextureID);

	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 저장소 루트 기준 경로의 픽셀 셰이더를 화면 전체 후처리용 그리기 설정으로 등록한다.
	 * 같은 경로는 등록된 ID를 재사용한다. 성공은 셰이더 컴파일 성공을 뜻하지 않는다. 실패하면 false를 반환하고 출력값은 0이다.
	 */
	bool PreparePostProcessShader(const std::string& shaderPath, Hakko::DataHub::DrawPropID& outDrawPropID);
}
