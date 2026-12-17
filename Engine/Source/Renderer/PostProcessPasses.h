#pragma once

#include "Renderer/SceneRenderRequest.h"

#include "DataHub_Interface.h"

#include <array>
#include <cstdint>
#include <vector>

/**
 * 레이어 후처리 칸(actionPPs) 전체의 배치와 매 프레임 설정을 맡는다. 칸 순서와 칸 사이의 설정 순서는 이 클래스 안에서만 정한다.
 * 블룸 텍스처는 레이어마다 한 묶음을 둔다. 텍스처는 DataHub가 소유하며 DataHub 종료 때 정리된다.
 * 레이어가 줄어도 텍스처는 남겨 두고, 같은 번호의 레이어가 다시 생기면 그대로 쓴다.
 * DataHub 초기화 뒤 메인 스레드에서 쓴다.
 */
class PostProcessPasses
{
public:
	/**
	 * 요청의 뷰 모드, 색 보정, 선명도와 후처리 목록에 맞춰 layer의 블룸, 톤맵, FXAA, 선명도와 사용자 후처리 칸을 설정한다. 매 프레임 그 요청이 쓰는 레이어마다 부른다.
	 * displayGamma는 DisplaySettings의 밝기 감마이며 view.usesDisplayGamma가 true이고 언릿이 아닐 때만 톤맵에 넣는다.
	 * width, height는 레이어 영역의 픽셀 크기이며 블룸 텍스처의 기준 크기다. 언릿이면 블룸을 끈다.
	 * 블룸 텍스처를 만들지 못한 레이어는 로그를 한 번 남기고 블룸 없이 그린다.
	 * 사용자 후처리 중 등록에 실패하거나 값이 MaxPostProcessParameters개를 넘는 것은 건너뛴다.
	 */
	void Configure(std::uint8_t layer, const SceneView& view, float displayGamma, std::uint32_t width, std::uint32_t height);

private:
	/** layer의 블룸 텍스처를 처음이면 만들고, 기준 크기가 바뀌었으면 크기만 바꾼다. 쓸 수 있으면 true다. */
	bool PrepareBloomChain(std::uint8_t layer, std::uint32_t width, std::uint32_t height);

	/** FirstCustomSlot부터 passes를 순서대로 채우고 남은 칸은 끈다. 칸에 올라간 후처리가 있으면 그 칸까지 장면 깊이 입력을 연다. */
	void ConfigureCustomPasses(std::uint8_t layer, const std::vector<PostProcessPass>& passes);

private:
	// 레이어 하나의 블룸 텍스처 상태다. 칸 번호가 레이어 번호다.
	struct BloomChainState
	{
		// 만든 텍스처의 기준 픽셀 크기다. 0이면 아직 만들지 않았다.
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		// true면 만들기나 크기 바꾸기에 실패한 레이어다. 같은 이름으로 다시 만들 수 없어 이후 블룸을 끈 채로 둔다.
		bool failed = false;
	};
	std::array<BloomChainState, RENDER_LAYER_MAX> bloomChains;
};
