#include "PostProcessPasses.h"

#include "Core/Log.h"
#include "Renderer/HakkoResources.h"

#include "DataHub.h"
#include "DataHub_Interface.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

namespace
{
	// 레이어 후처리 칸(actionPPs) 배치다. 앞 칸부터 실행한다.
	// 블룸은 톤맵 앞에서 HDR 색을 읽으므로 맨 앞에 두고, 단계마다 줄이기 칸 하나와 키우기(마지막은 합치기) 칸 하나를 쓴다.
	constexpr std::uint32_t BloomLevelCount = 3;
	constexpr std::uint8_t BloomFirstSlot = 0;
	constexpr std::uint8_t TonemapSlot = BloomFirstSlot + BloomLevelCount * 2;
	constexpr std::uint8_t FxaaSlot = TonemapSlot + 1;
	// 선명도는 FXAA가 편 가장자리를 다시 세우지 않도록 FXAA 뒤에 둔다.
	constexpr std::uint8_t SharpenSlot = FxaaSlot + 1;
	// 사용자 후처리는 톤맵, FXAA와 선명도 결과를 읽는다.
	constexpr std::size_t FirstCustomSlot = SharpenSlot + 1;

	static_assert(BloomLevelCount <= RENDER_BLOOM_LEVEL_MAX, "블룸 단계 수가 렌더러 한도를 넘음");
	static_assert(FirstCustomSlot < RENDER_BUILTIN_PP_MAX, "사용자 후처리 칸이 없음");
	static_assert(MaxPostProcessParameters == RENDER_EDIT_CUSTOM_VALUE_MAX, "후처리 값 최대 개수가 렌더러 액션 데이터 칸 수와 다름");

	Hakko::DataHub::Tonemap_Mode ToTonemapMode(TonemapCurve curve)
	{
		switch (curve)
		{
		case TonemapCurve::AgX: return Hakko::DataHub::Tonemap_Mode_AgX;
		case TonemapCurve::Neutral: return Hakko::DataHub::Tonemap_Mode_Neutral;
		case TonemapCurve::GT: return Hakko::DataHub::Tonemap_Mode_GT;
		case TonemapCurve::Reinhard: return Hakko::DataHub::Tonemap_Mode_Reinhard;
		case TonemapCurve::Clamp: return Hakko::DataHub::Tonemap_Mode_None;
		case TonemapCurve::ACES:
		default: return Hakko::DataHub::Tonemap_Mode_ACES;
		}
	}

	DirectX::XMFLOAT3 ToFloat3(const Vector3& value)
	{
		return { value.x, value.y, value.z };
	}

	// 언릿은 곡선과 색 보정 없이 0~1로 자르기만 한다. gamma는 1이면 그대로, 클수록 어두운 부분이 밝아진다.
	void ConfigureTonemap(std::uint8_t layer, const SceneView& view, bool isUnlit, float gamma)
	{
		Hakko::DataHub::RTB_SetTonemap tonemap{};
		tonemap.ppSlot = TonemapSlot;
		if (isUnlit)
		{
			tonemap.mode = Hakko::DataHub::Tonemap_Mode_None;
			Hakko::DataHub::SendRTB(tonemap, layer);
			return;
		}

		const ColorGradingSettings& grading = view.colorGrading;
		tonemap.mode = ToTonemapMode(grading.curve);
		tonemap.exposureEV = grading.exposure;
		tonemap.temperature = grading.temperature;
		tonemap.tint = grading.tint;
		tonemap.gainR = grading.colorGain.x;
		tonemap.gainG = grading.colorGain.y;
		tonemap.gainB = grading.colorGain.z;
		tonemap.contrast = grading.contrast;
		tonemap.saturation = view.saturation;
		tonemap.vibrance = grading.vibrance;
		tonemap.shadows = ToFloat3(grading.shadows);
		tonemap.midtones = ToFloat3(grading.midtones);
		tonemap.highlights = ToFloat3(grading.highlights);
		tonemap.gamma = gamma;
		Hakko::DataHub::SendRTB(tonemap, layer);
	}

	// layer의 블룸 텍스처와 texProp 이름 앞부분이다. 렌더러가 뒤에 단계 번호를 붙인다. 짧아 문자열 할당이 없다.
	std::string MakeBloomChainName(std::uint8_t layer)
	{
		return "Bloom_L" + std::to_string(layer) + "_";
	}

	// 블룸 단계 level의 텍스처 한 변 크기다. 렌더러 CreateBloomChain과 같은 계산(기준 크기 / 2^(level + 1), 최소 1)이다.
	std::uint32_t GetBloomLevelSize(std::uint32_t baseSize, std::uint32_t level)
	{
		return (std::max)(baseSize >> (level + 1), 1U);
	}
}

void PostProcessPasses::Configure(std::uint8_t layer, const SceneView& view, float displayGamma, std::uint32_t width, std::uint32_t height)
{
	const bool isUnlit = view.viewMode == SceneViewMode::Unlit;

	// 블룸은 확인용인 언릿에서 끈다. 끌 때도 렌더러가 단계 수로 칸 범위를 정하므로 단계 수를 채운다.
	const std::string bloomName = MakeBloomChainName(layer);
	Hakko::DataHub::RTB_SetBloom bloom{};
	bloom.enable = !isUnlit && PrepareBloomChain(layer, width, height);
	bloom.ppSlot = BloomFirstSlot;
	bloom.chain = Hakko::DataHub::BloomChain{ bloomName, BloomLevelCount, width, height };
	Hakko::DataHub::SendRTB(bloom, layer);

	// 언릿은 톤맵 곡선과 색 보정 없이 0~1로 자르기만 하고 선명도와 사용자 후처리를 건너뛴다. FXAA는 그대로 둔다.
	ConfigureTonemap(layer, view, isUnlit, !isUnlit && view.usesDisplayGamma ? displayGamma : 1.0f);

	// 가장자리를 따라 찾아가는 품질판이다. 완만한 사선의 긴 계단까지 편다.
	Hakko::DataHub::RTB_SetFXAAQuality antialiasing{};
	antialiasing.ppSlot = FxaaSlot;
	Hakko::DataHub::SendRTB(antialiasing, layer);

	// 끄면 칸을 비워 노드가 생기지 않게 한다.
	Hakko::DataHub::RTB_SetSharpen sharpen{};
	sharpen.enable = !isUnlit && view.sharpness > 0.0f;
	sharpen.ppSlot = SharpenSlot;
	sharpen.sharpness = view.sharpness;
	Hakko::DataHub::SendRTB(sharpen, layer);

	// 깊이 입력을 마지막에 정하므로, 칸 설정을 기본값으로 되돌리는 후처리 설정은 모두 이보다 먼저 보낸다.
	static const std::vector<PostProcessPass> NoPasses;
	ConfigureCustomPasses(layer, isUnlit ? NoPasses : view.postProcessPasses);
}

bool PostProcessPasses::PrepareBloomChain(std::uint8_t layer, std::uint32_t width, std::uint32_t height)
{
	BloomChainState& state = bloomChains[layer];
	if (state.failed || width == 0 || height == 0) { return false; }
	if (state.width == width && state.height == height) { return true; }

	const std::string name = MakeBloomChainName(layer);
	if (state.width == 0)
	{
		// 텍스처와 texProp은 만든 프레임에 업로드 요청을 보내야 렌더러에 생긴다.
		const Hakko::DataHub::BloomChain chain = Hakko::DataHub::CreateBloomChain(name.c_str(), width, height, BloomLevelCount);
		if (chain.levels == 0)
		{
			Log::Write(LogLevel::Error, "Engine", "Failed to create bloom textures for layer " + std::to_string(layer));
			state.failed = true;
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);
		upload.command = Hakko::DataHub::RTBCMD_Upload_Prop;
		Hakko::DataHub::SendRTB(upload);
	}
	else
	{
		// 같은 이름(같은 ID)을 유지한 채 크기만 바꾼다. 렌더러가 이 텍스처를 읽는 texProp의 뷰도 다시 만든다.
		const std::wstring wideName(name.begin(), name.end());
		for (std::uint32_t level = 0; level < BloomLevelCount; ++level)
		{
			Hakko::DataHub::Texture texture{};
			texture.data.format = Hakko::DataHub::TextureReadFormat::RGBA16_Float;
			texture.data.textureType = Hakko::DataHub::TextureType_2D;
			texture.data.width = GetBloomLevelSize(width, level);
			texture.data.height = GetBloomLevelSize(height, level);
			texture.usage = Hakko::DataHub::TextureUsage_RT;

			if (!Hakko::DataHub::UpdateTexture(wideName + std::to_wstring(level), std::move(texture)))
			{
				Log::Write(LogLevel::Error, "Engine", "Failed to resize bloom textures for layer " + std::to_string(layer));
				state.failed = true;
				return false;
			}
		}

		Hakko::DataHub::RTB_UpdateResources update{};
		update.command = Hakko::DataHub::RTBCMD_Update_Resource;
		Hakko::DataHub::SendRTB(update);
	}

	state.width = width;
	state.height = height;
	return true;
}

void PostProcessPasses::ConfigureCustomPasses(std::uint8_t layer, const std::vector<PostProcessPass>& passes)
{
	auto& slots = Hakko::DataHub::LayerList[layer].actionPPs;
	std::size_t slot = FirstCustomSlot;

	for (const PostProcessPass& pass : passes)
	{
		if (slot >= slots.size())
		{
			Log::Write(LogLevel::Warning, "Engine", "Too many post process passes");
			break;
		}
		if (pass.parameters.size() > MaxPostProcessParameters)
		{
			Log::Write(LogLevel::Error, "Engine", "Too many post process parameters: " + pass.shaderPath);
			continue;
		}

		// 등록에 실패한 후처리는 건너뛰고 다음 후처리가 같은 칸을 쓴다.
		Hakko::DataHub::DrawPropID drawPropID = 0;
		if (!HakkoResources::PreparePostProcessShader(pass.shaderPath, drawPropID)) { continue; }

		Hakko::DataHub::DtB_EditCustom data = Hakko::DataHub::DtB_EditCustom();
		std::copy(pass.parameters.begin(), pass.parameters.end(), data.values);

		// 칸마다 값 묶음 하나를 만들어 두고 다음 프레임부터는 내용만 바꾼다.
		Hakko::DataHub::RTB_ActionEdit& action = slots[slot];
		action.drawProp = drawPropID;
		if (action.actionDataBoxId == 0) { action.actionDataBoxId = Hakko::DataHub::AddDataBox(data); }
		else { Hakko::DataHub::UpdateDataBox(action.actionDataBoxId, data); }

		++slot;
	}

	// 사용자 후처리가 있으면 마지막으로 쓴 칸까지 장면 깊이를 g_SR8로 넘긴다.
	// 칸 0부터 연다. 렌더러는 drawProp이 있는 칸만 노드로 만들고, 첫 노드가 반투명 액션의 깊이를 읽기용으로 받으며 뒤 노드는 앞 노드의 것을 물려받는다.
	// 없으면 렌더러 기본값(받지 않음)으로 둔다.
	const std::size_t depthSlotCount = slot > FirstCustomSlot ? slot : 0;
	for (std::size_t index = 0; index < slots.size(); ++index)
	{
		slots[index].inputs[0].DSInputType = index < depthSlotCount ? Hakko::DataHub::Action_InputType_Convert : Hakko::DataHub::Action_Input_OrderOnly;
	}

	// 지난 프레임에 이 레이어를 쓴 다른 요청의 후처리가 남지 않게 한다.
	for (; slot < slots.size(); ++slot) { slots[slot].drawProp = 0; }
}
