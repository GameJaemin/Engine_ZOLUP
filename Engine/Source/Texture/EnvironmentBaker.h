#pragma once

struct TexturePixelData;

/**
 * 원본 환경 큐브에서 IBL용 반사 큐브와 확산 큐브를 CPU로 굽는다.
 * 결과는 Hakko 셰이더 규칙을 따른다. 반사 큐브 밉 m의 거칠기는 m / (밉 수 - 1)이고 확산 큐브는 밉 1장이다.
 */
namespace EnvironmentBaker
{
	/**
	 * source(RGBA16Float, 6면)로 반사 큐브와 확산 큐브를 굽는다. 둘 다 RGBA16Float, 6면이다.
	 * outSpecular는 한 변 min(원본, 256), 밉 최대 6개이고 밉 m의 거칠기는 m / (밉 수 - 1)이다.
	 * outDiffuse는 한 변 min(원본, 32), 밉 1개이고 방향마다 반구 하늘빛의 cos 가중 평균이다.
	 * 실패하면 false이고 두 출력은 바꾸지 않는다.
	 */
	bool Bake(const TexturePixelData& source, TexturePixelData& outSpecular, TexturePixelData& outDiffuse);
}
