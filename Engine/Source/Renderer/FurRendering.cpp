#include "Renderer/FurRendering.h"

#include "Core/Log.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/HakkoResources.h"
#include "Renderer/Material.h"

#include "DataHub.h"
#include "DataHub_DataBoxCustomizer.h"
#include "DataHub_Interface.h"

#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
	// 털 컴퓨트의 스레드 그룹 크기다. fur.hlsli의 FUR_GROUP과 같아야 하며, 버퍼 칸 수를 이 배수로 올린다.
	constexpr std::uint32_t FurThreadGroupSize = 64;

	std::wstring MakeSourceName(const std::wstring& name) { return name + L"_Source"; }
	std::wstring MakeShellName(const std::wstring& name) { return name + L"_Shell"; }
	std::wstring MakePlainName(const std::wstring& name) { return name + L"_Plain"; }

	// 털 컴퓨트의 확장 데이터 칸이다(furSim_CS.hlsl의 ACTION_EXT_CB 번호).
	constexpr std::uint8_t ComputeGeneralSlot = 0;
	constexpr std::uint8_t ComputeSimSlot = 1;
	// 뼈 행렬 칸이다. 스킨 메시가 아니면 0(빈 데이터)이며, 정점에 가중치가 없으면 셰이더가 읽지 않는다.
	constexpr std::uint8_t ComputeBoneSlot = 2;

	DirectX::XMFLOAT3 ToFloat3(const Vector3& value) { return { value.x, value.y, value.z }; }

	/** buffers의 셸 메시로 draw의 불투명 요청을 outOpaque에 채운다. outOpaque는 값 초기화해 넘긴다. 셸 메시가 없으면 false다. */
	bool MakeShellOpaque(const FurRendering::FurBuffers& buffers, const FurRendering::ShellDraw& draw, Hakko::DataHub::RTB_DrawOPQ& outOpaque)
	{
		const Hakko::DataHub::MeshID meshID = Hakko::DataHub::GetMeshId(MakeShellName(buffers.name));
		if (meshID == 0) { return false; }

		outOpaque.alphaClip = true;
		outOpaque.drawProp = draw.drawProp;
		outOpaque.texProp = draw.texProp;
		outOpaque.meshId = meshID;
		// 털 섹션들은 버퍼를 만들 때 서브메시 하나로 합쳤다.
		outOpaque.subMeshId = 0;
		outOpaque.generalId = draw.generalId;
		outOpaque.instanceCount = draw.shellCount + 1;
		return true;
	}

	// 털 셰이더 폴더다. 렌더러가 셰이더 파일의 폴더도 include 경로로 넘겨 옆의 fur.hlsli를 찾는다.
	constexpr const char* FurShaderDirectory = "Engine/Content/Shaders/Fur/";

	// 털 계산 셰이더 파일 이름이다. 등록과 조회가 같은 이름을 쓴다.
	constexpr const char* SimulationShaderFileName = "furSim_CS.hlsl";

	/** 털 셰이더 폴더의 fileName을 등록하고 ID를 반환한다. 이미 등록했으면 그 ID다. 실패하면 로그를 남기고 0을 반환한다. */
	Hakko::DataHub::ShaderID RegisterFurShader(const char* fileName, Hakko::DataHub::ShaderType shaderType)
	{
		return HakkoResources::FindOrRegisterShader(std::string(FurShaderDirectory) + fileName, shaderType);
	}

	/** name의 DrawProp을 만든다. 이미 있으면 그대로 쓴다. 실패하면 로그를 남기고 false를 반환한다. */
	bool CreateFurDrawProp(const char* name, const Hakko::DataHub::DrawProp& prop)
	{
		if (Hakko::DataHub::GetDrawPropId(name) != 0) { return true; }
		if (Hakko::DataHub::CreateDrawProp(name, prop) != 0) { return true; }
		Log::Write(LogLevel::Error, "Fur", std::string("Failed to create fur draw setting: ") + name);
		return false;
	}

	// 포워드 OPQ에서 셸을 그리는 설정이다. 셸 설정과 같고 깊이만 EQUAL, 쓰기 없음이다.
	// LESS_EQUAL이면 프리패스에서 잘려 나간 바깥 셸도 남은 깊이보다 앞이라 통과해 PS를 다 돈다. EQUAL이면 프리패스에서 살아남은 한 장만 칠한다.
	// 프리패스와 OPQ는 같은 VS 바이너리를 써서 깊이 값이 비트까지 같다.
	constexpr const char* ShellOpaqueEqualDrawPropName = "Fur_Shell_OPQEqual";
	constexpr const char* ShellToonOpaqueEqualDrawPropName = "Fur_Shell_Toon_OPQEqual";

	/** drawProp이 셸 설정이면 OPQ용 EQUAL 짝을, 아니면 drawProp을 그대로 반환한다. 짝이 없으면 drawProp이다. */
	Hakko::DataHub::DrawPropID FindOpaqueEqualTwin(Hakko::DataHub::DrawPropID drawProp)
	{
		const char* twinName = nullptr;
		if (drawProp == Hakko::DataHub::GetDrawPropId(FurRendering::ShellDrawPropName)) { twinName = ShellOpaqueEqualDrawPropName; }
		else if (drawProp == Hakko::DataHub::GetDrawPropId(FurRendering::ShellToonDrawPropName)) { twinName = ShellToonOpaqueEqualDrawPropName; }
		if (twinName == nullptr) { return drawProp; }

		const Hakko::DataHub::DrawPropID twin = Hakko::DataHub::GetDrawPropId(twinName);
		return twin != 0 ? twin : drawProp;
	}

	/** opaque를 칸 FurParamsSlot에 furParamsId를 꽂아 layer의 불투명 액션에 보낸다. 디퍼드는 GBuffer, 포워드는 EarlyZ와 OPQ다. 레이어가 없으면 false다. */
	bool SendOpaqueWithFurParams(const Hakko::DataHub::RTB_DrawOPQ& opaque, Hakko::DataHub::DataBoxID furParamsId, std::uint8_t layer)
	{
		if (layer >= Hakko::DataHub::LayerList.size()) { return false; }

		// 칸 FurParamsSlot을 채우려고 기본 SendRTB(RTB_DrawOPQ) 대신 요청을 직접 만들어 같은 액션에 넣는다.
		Hakko::DataHub::RTB_DrawRequest request = Hakko::DataHub::MakeDrawRequest(opaque);
		request.dataBoxIds[FurRendering::FurParamsSlot] = furParamsId;

		Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[layer];
		if (target.pipelineType == Hakko::DataHub::Layer_PipelineType_Deferred)
		{
			Hakko::DataHub::SendRTB(request, target.actionGBuffer);
			return true;
		}
		if (!target.actionEarlyZ.output.useDS)
		{
			Hakko::DataHub::SendRTB(request, target.actionOPQ);
			return true;
		}

		// 프리패스가 깊이를 다 써 두었으므로 OPQ의 셸은 그 깊이와 같은 조각만 칠한다.
		Hakko::DataHub::SendRTB(request, target.actionEarlyZ);
		Hakko::DataHub::RTB_DrawOPQ equalOpaque = opaque;
		equalOpaque.drawProp = FindOpaqueEqualTwin(opaque.drawProp);
		Hakko::DataHub::RTB_DrawRequest equalRequest = Hakko::DataHub::MakeDrawRequest(equalOpaque);
		equalRequest.dataBoxIds[FurRendering::FurParamsSlot] = furParamsId;
		Hakko::DataHub::SendRTB(equalRequest, target.actionOPQ);
		return true;
	}
}

namespace FurRendering
{
	void RegisterDataBoxTypes()
	{
		Hakko::DataHub::DataBoxCustomizer::RegisterCustomDataBox<DtB_Fur>();
		Hakko::DataHub::DataBoxCustomizer::RegisterCustomDataBox<DtB_FurSim>();
	}

	bool RegisterShaders()
	{
		// 하나가 실패해도 나머지 오류도 한 번에 보이도록 모두 등록해 본다.
		const Hakko::DataHub::ShaderID simulationCS = RegisterFurShader(SimulationShaderFileName, Hakko::DataHub::ShaderType_CS);
		const Hakko::DataHub::ShaderID shellVS = RegisterFurShader("furShell_VS.hlsl", Hakko::DataHub::ShaderType_VS);
		const Hakko::DataHub::ShaderID shadowVS = RegisterFurShader("furShellShadow_VS.hlsl", Hakko::DataHub::ShaderType_VS);
		const Hakko::DataHub::ShaderID shellPS = RegisterFurShader("furShell_PS.hlsl", Hakko::DataHub::ShaderType_PS);
		const Hakko::DataHub::ShaderID shellToonPS = RegisterFurShader("furShellToon_PS.hlsl", Hakko::DataHub::ShaderType_PS);
		const Hakko::DataHub::ShaderID plainToonPS = RegisterFurShader("plainToon_PS.hlsl", Hakko::DataHub::ShaderType_PS);
		if (simulationCS == 0 || shellVS == 0 || shadowVS == 0 || shellPS == 0 || shellToonPS == 0 || plainToonPS == 0) { return false; }

		// 털 셸은 털 사이를 잘라 내므로 AlphaClip으로 그린다. 정점은 털 컴퓨트 결과 버퍼를 정적 정점으로 읽는다.
		Hakko::DataHub::DrawProp shell{};
		shell.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Opaque;
		shell.cullType = Hakko::DataHub::DrawProp_CullType_Back;
		shell.blendType = Hakko::DataHub::DrawProp_BlendType_AlphaClip;
		shell.vertexType = Hakko::DataHub::VertexType_Static;
		shell.VSId = shellVS;
		shell.PSId = shellPS;

		Hakko::DataHub::DrawProp shellToon = shell;
		shellToon.PSId = shellToonPS;

		Hakko::DataHub::DrawProp shellOpaqueEqual = shell;
		shellOpaqueEqual.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Equal;
		Hakko::DataHub::DrawProp shellToonOpaqueEqual = shellToon;
		shellToonOpaqueEqual.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Equal;

		Hakko::DataHub::DrawProp shellShadow = shell;
		shellShadow.VSId = shadowVS;
		shellShadow.depthBias = Hakko::DataHub::DrawProp_DepthBias_ShadowCaster;

		// Toon 재질은 렌더러 기본 월드 VS로 일반 메시를 불투명하게 그린다. 정적과 스킨 메시는 정점 종류만 다르다.
		Hakko::DataHub::DrawProp plainToon{};
		plainToon.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Opaque;
		plainToon.cullType = Hakko::DataHub::DrawProp_CullType_Back;
		plainToon.blendType = Hakko::DataHub::DrawProp_BlendType_None;
		plainToon.fillType = Hakko::DataHub::DrawProp_FillType_Solid;
		plainToon.depthBias = Hakko::DataHub::DrawProp_DepthBias_None;
		plainToon.topology = Hakko::DataHub::DrawProp_Topology_TriangleList;
		plainToon.vertexType = Hakko::DataHub::VertexType_Static;
		plainToon.VSId = RESERVED_SHADER_WORLD_VS_ID;
		plainToon.PSId = plainToonPS;

		Hakko::DataHub::DrawProp plainToonSkinned = plainToon;
		plainToonSkinned.vertexType = Hakko::DataHub::VertexType_Skinned;

		// 실패한 것을 모두 로그로 남기려고 &&가 아니라 &로 이어 모두 만들어 본다.
		const bool created = CreateFurDrawProp(ShellDrawPropName, shell)
			& CreateFurDrawProp(ShellToonDrawPropName, shellToon)
			& CreateFurDrawProp(ShellOpaqueEqualDrawPropName, shellOpaqueEqual)
			& CreateFurDrawProp(ShellToonOpaqueEqualDrawPropName, shellToonOpaqueEqual)
			& CreateFurDrawProp(ShellShadowDrawPropName, shellShadow)
			& CreateFurDrawProp(PlainToonDrawPropName, plainToon)
			& CreateFurDrawProp(PlainToonSkinnedDrawPropName, plainToonSkinned);
		return created;
	}

	void ConfigureLayer(std::uint8_t layer)
	{
		if (layer >= Hakko::DataHub::LayerList.size()) { return; }

		const Hakko::DataHub::DataBoxTID furType = Hakko::DataHub::DataBoxCustomizer::GetTypeId<DtB_Fur>();
		Hakko::DataHub::RTB_Layer& target = Hakko::DataHub::LayerList[layer];
		Hakko::DataHub::SetActionDataType(target.actionEarlyZ, FurParamsSlot, furType);
		Hakko::DataHub::SetActionDataType(target.actionGBuffer, FurParamsSlot, furType);
		Hakko::DataHub::SetActionDataType(target.actionOPQ, FurParamsSlot, furType);
		for (Hakko::DataHub::RTB_ActionDraw& action : target.actionGlobalSDWs) { Hakko::DataHub::SetActionDataType(action, FurParamsSlot, furType); }
		for (Hakko::DataHub::RTB_ActionDraw& action : target.actionLocalSDWs) { Hakko::DataHub::SetActionDataType(action, FurParamsSlot, furType); }
	}
}

FurRendering::FurBuffers FurRendering::CreateFurBuffers(std::wstring name, const StaticMesh& mesh, std::span<const std::size_t> sectionIndices)
{
	FurBuffers result;
	result.name = std::move(name);

	// 고른 섹션이 쓰는 정점에 처음 나온 순서대로 새 번호를 준다. 털이 아닌 섹션의 정점은 버퍼에 넣지 않는다.
	std::unordered_map<std::uint32_t, Hakko::DataHub::VIndex> newIndexByOldIndex;
	std::vector<Hakko::DataHub::VertexSkinned> vertices;
	std::vector<Hakko::DataHub::VIndex> indices;
	for (const std::size_t sectionIndex : sectionIndices)
	{
		const StaticMeshSection section = mesh.GetSection(sectionIndex);
		const std::uint32_t endIndex = section.firstIndex + section.indexCount;
		for (std::uint32_t i = section.firstIndex; i < endIndex; ++i)
		{
			const std::uint32_t oldIndex = mesh.indices[i];
			const auto [found, inserted] = newIndexByOldIndex.try_emplace(oldIndex, static_cast<Hakko::DataHub::VIndex>(vertices.size()));
			if (inserted) { vertices.push_back(HakkoResources::MakeSkinnedVertex(mesh, oldIndex)); }
			indices.push_back(found->second);
		}
	}
	if (indices.empty())
	{
		Log::Write(LogLevel::Warning, "Fur", "Fur sections have no triangles");
		return result;
	}

	const std::uint32_t vertexCount = static_cast<std::uint32_t>(vertices.size());
	const std::uint32_t bufferCount = (vertexCount + FurThreadGroupSize - 1) / FurThreadGroupSize * FurThreadGroupSize;

	// 원본은 스킨 정점 그대로다. 정점 수 밖의 칸은 0으로 두며 컴퓨트가 읽지 않는다.
	Hakko::DataHub::ComputeBuffer source;
	source.stride = sizeof(Hakko::DataHub::VertexSkinned);
	source.count = bufferCount;
	source.data.resize(static_cast<std::size_t>(source.stride) * bufferCount);
	std::memcpy(source.data.data(), vertices.data(), sizeof(Hakko::DataHub::VertexSkinned) * vertexCount);

	// 셸과 일반 결과는 컴퓨트가 쓰는 일반 정점 배치라 내용 없이 크기만 정한다.
	Hakko::DataHub::ComputeBuffer output;
	output.stride = sizeof(Hakko::DataHub::VertexStatic);
	output.count = bufferCount;

	const std::wstring sourceName = MakeSourceName(result.name);
	const std::wstring shellName = MakeShellName(result.name);
	const std::wstring plainName = MakePlainName(result.name);
	const std::vector<Hakko::DataHub::SubMesh> subMeshes = { { 0, static_cast<std::uint32_t>(indices.size()), 0 } };

	const bool sourceCreated = Hakko::DataHub::CreateComputeBuffer(sourceName.c_str(), source) != 0;
	const bool shellCreated = sourceCreated && Hakko::DataHub::CreateComputeBuffer(shellName.c_str(), output) != 0;
	const bool plainCreated = shellCreated && Hakko::DataHub::CreateComputeBuffer(plainName.c_str(), output) != 0;
	const bool shellLinked = plainCreated && Hakko::DataHub::LinkComputeBufferAsMesh(shellName.c_str(), shellName.c_str(), std::vector<Hakko::DataHub::VIndex>(indices), std::vector<Hakko::DataHub::SubMesh>(subMeshes)) != 0;
	const bool plainLinked = shellLinked && Hakko::DataHub::LinkComputeBufferAsMesh(plainName.c_str(), plainName.c_str(), std::move(indices), std::vector<Hakko::DataHub::SubMesh>(subMeshes)) != 0;

	// 만든 것은 성공과 실패에 상관없이 같은 프레임에 업로드해야 이후 해제로 ID가 어긋나지 않는다.
	if (sourceCreated)
	{
		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);
	}

	if (plainLinked)
	{
		result.vertexCount = vertexCount;
		result.bufferCount = bufferCount;
		return result;
	}

	// 실패 이유는 렌더러 보고에 남는다. 만든 것만 되돌린다.
	Log::Write(LogLevel::Warning, "Fur", "Failed to create fur buffers");
	if (shellLinked) { Hakko::DataHub::ReleaseMesh(shellName); }
	if (plainCreated) { Hakko::DataHub::ReleaseComputeBuffer(plainName); }
	if (shellCreated) { Hakko::DataHub::ReleaseComputeBuffer(shellName); }
	if (sourceCreated)
	{
		Hakko::DataHub::ReleaseComputeBuffer(sourceName);
		Hakko::DataHub::RTB_UpdateResources release{};
		release.command = Hakko::DataHub::RTBCMD_Release_Resource;
		Hakko::DataHub::SendRTB(release);
	}
	return result;
}

void FurRendering::ReleaseFurBuffers(const FurBuffers& buffers)
{
	if (buffers.bufferCount == 0) { return; }

	// 연결 메시를 버퍼보다 먼저 해제한다(FurViewer와 같은 순서).
	const std::wstring shellName = MakeShellName(buffers.name);
	const std::wstring plainName = MakePlainName(buffers.name);
	const bool released = Hakko::DataHub::ReleaseMesh(shellName)
		& Hakko::DataHub::ReleaseMesh(plainName)
		& Hakko::DataHub::ReleaseComputeBuffer(shellName)
		& Hakko::DataHub::ReleaseComputeBuffer(plainName)
		& Hakko::DataHub::ReleaseComputeBuffer(MakeSourceName(buffers.name));
	if (!released) { Log::Write(LogLevel::Warning, "Fur", "Failed to release some fur buffers"); }

	Hakko::DataHub::RTB_UpdateResources release{};
	release.command = Hakko::DataHub::RTBCMD_Release_Resource;
	Hakko::DataHub::SendRTB(release);
}

DtB_Fur FurRendering::MakeFurParams(const FurMaterialParameters& fur, const ToonShadeParameters& toon, bool hasMask, std::uint32_t viewFlags)
{
	DtB_Fur params{};
	params.length = fur.length;
	params.shellCount = static_cast<std::uint32_t>(fur.shellCount);
	params.densityU = fur.densityU;
	params.densityV = fur.densityV;
	params.thickness = fur.thickness;
	params.minLength = fur.minLength;
	params.rootDarkness = fur.rootDarkness;
	params.bendCurve = fur.bendCurve;
	params.rootColor = ToFloat3(fur.rootColor);
	params.body = fur.body;
	params.tipColor = ToFloat3(fur.tipColor);
	params.tipSharp = fur.tipSharp;
	params.scatter = fur.scatter;
	params.colorJitter = fur.colorJitter;
	params.fineDensity = fur.fineDensity;
	params.fineVariation = fur.fineVariation;
	params.flags = (hasMask ? FurFlag_UseMap : 0U) | (fur.multiplyBaseColorTexture ? FurFlag_TexBlend : 0U) | viewFlags;
	params.wrap = fur.wrap;
	params.shadeColor = ToFloat3(toon.shadeColor);
	params.shadeStrength = toon.shadeStrength;
	params.shadeThreshold = toon.shadeThreshold;
	params.shadeSoftness = toon.shadeSoftness;
	params.shadeJitter = fur.shadeJitter;
	params.envAmount = toon.envAmount;
	params.rimStrength = toon.rimStrength;
	params.rimPower = toon.rimPower;
	params.backStrength = fur.backStrength;
	params.backPower = fur.backPower;
	params.specStrength = toon.specStrength;
	params.ambient = toon.ambient;
	return params;
}

DtB_FurSim FurRendering::MakeFurSim(const FurMaterialParameters& fur, std::uint32_t vertexCount, float deltaSeconds, bool reset)
{
	DtB_FurSim sim{};
	sim.length = fur.length;
	sim.stiffness = fur.stiffness;
	sim.damping = fur.damping;
	sim.dt = deltaSeconds;
	sim.gravity = ToFloat3(fur.gravity);
	sim.vertexCount = vertexCount;
	sim.comb = ToFloat3(fur.comb);
	sim.reset = reset ? 1U : 0U;
	return sim;
}

Hakko::DataHub::DrawPropID FurRendering::FindShellDrawProp(bool useToon)
{
	return Hakko::DataHub::GetDrawPropId(useToon ? ShellToonDrawPropName : ShellDrawPropName);
}

bool FurRendering::SetCompute(const FurBuffers& buffers, std::uint8_t layer, std::uint8_t slot, Hakko::DataHub::DataBoxID generalId, Hakko::DataHub::DataBoxID simId, Hakko::DataHub::DataBoxID boneId)
{
	if (layer >= Hakko::DataHub::LayerList.size() || slot >= RENDER_BUILTIN_PRECOMPUTE_MAX) { return false; }

	Hakko::DataHub::RTB_ActionCompute& action = Hakko::DataHub::LayerList[layer].actionPreComputes[slot];
	const Hakko::DataHub::CSBufferID sourceID = Hakko::DataHub::GetComputeBufferId(MakeSourceName(buffers.name));
	const Hakko::DataHub::CSBufferID shellID = Hakko::DataHub::GetComputeBufferId(MakeShellName(buffers.name));
	const Hakko::DataHub::CSBufferID plainID = Hakko::DataHub::GetComputeBufferId(MakePlainName(buffers.name));
	// 등록 실패는 RegisterShaders가 이미 남겼다.
	const Hakko::DataHub::ShaderID shaderID = HakkoResources::FindShader(std::string(FurShaderDirectory) + SimulationShaderFileName);
	if (buffers.bufferCount == 0 || shaderID == 0 || sourceID == 0 || shellID == 0 || plainID == 0)
	{
		action.csId = 0;
		return false;
	}

	action.csId = shaderID;
	action.dispatchX = buffers.bufferCount / FurThreadGroupSize;
	action.dispatchY = 1;
	action.dispatchZ = 1;
	action.reads.fill({});
	action.writes.fill({});
	action.reads[0] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, sourceID };
	action.writes[0] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, shellID };
	action.writes[1] = { Hakko::DataHub::ActionCompute_Binding_Type_Buffer, plainID };

	Hakko::DataHub::SetActionDataType(action, ComputeGeneralSlot, Hakko::DataHub::DataBoxType_DataBox_Render3DGeneral);
	Hakko::DataHub::SetActionDataType(action, ComputeSimSlot, Hakko::DataHub::DataBoxCustomizer::GetTypeId<DtB_FurSim>());
	Hakko::DataHub::SetActionDataType(action, ComputeBoneSlot, Hakko::DataHub::DataBoxType_DataBox_Render3DOptional);
	action.extDataBoxIds.fill(0);
	action.extDataBoxIds[ComputeGeneralSlot] = generalId;
	action.extDataBoxIds[ComputeSimSlot] = simId;
	action.extDataBoxIds[ComputeBoneSlot] = boneId;
	return true;
}

bool FurRendering::SendShellDraw(const FurBuffers& buffers, const ShellDraw& draw, std::uint8_t layer)
{
	Hakko::DataHub::RTB_DrawOPQ opaque{};
	if (!MakeShellOpaque(buffers, draw, opaque)) { return false; }
	return SendOpaqueWithFurParams(opaque, draw.furParamsId, layer);
}

DtB_Fur FurRendering::MakePlainToonParams(const ToonShadeParameters& toon)
{
	DtB_Fur params{};
	params.shadeColor = ToFloat3(toon.shadeColor);
	params.shadeStrength = toon.shadeStrength;
	params.shadeThreshold = toon.shadeThreshold;
	params.shadeSoftness = toon.shadeSoftness;
	params.envAmount = toon.envAmount;
	params.rimStrength = toon.rimStrength;
	params.rimPower = toon.rimPower;
	params.specStrength = toon.specStrength;
	params.ambient = toon.ambient;
	return params;
}

Hakko::DataHub::DrawPropID FurRendering::FindPlainToonDrawProp(bool isSkinned)
{
	return Hakko::DataHub::GetDrawPropId(isSkinned ? PlainToonSkinnedDrawPropName : PlainToonDrawPropName);
}

bool FurRendering::SendPlainToonDraw(const Hakko::DataHub::RTB_DrawOPQ& opaque, Hakko::DataHub::DataBoxID toonParamsId, std::uint8_t layer)
{
	return SendOpaqueWithFurParams(opaque, toonParamsId, layer);
}

bool FurRendering::SendShellShadow(const FurBuffers& buffers, const ShellDraw& draw, Hakko::DataHub::RenderTransferBox_ActionDraw& shadowAction)
{
	const Hakko::DataHub::DrawPropID shadowDrawProp = Hakko::DataHub::GetDrawPropId(ShellShadowDrawPropName);
	Hakko::DataHub::RTB_DrawOPQ opaque{};
	if (shadowDrawProp == 0 || !MakeShellOpaque(buffers, draw, opaque)) { return false; }

	// 털 그림자 셰이더도 칸 FurParamsSlot을 읽으므로 요청을 직접 만들어 그림자 액션에 넣는다.
	Hakko::DataHub::RTB_DrawRequest request = Hakko::DataHub::MakeDrawRequest(Hakko::DataHub::MakeShadowRequest(opaque, shadowDrawProp));
	request.dataBoxIds[FurParamsSlot] = draw.furParamsId;
	Hakko::DataHub::SendRTB(request, shadowAction);
	return true;
}

Hakko::DataHub::MeshID FurRendering::FindPlainMeshId(const FurBuffers& buffers)
{
	return Hakko::DataHub::GetMeshId(MakePlainName(buffers.name));
}
