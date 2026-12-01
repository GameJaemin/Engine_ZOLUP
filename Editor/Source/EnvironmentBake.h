#pragma once

#include "Texture/BakedEnvironmentFile.h"

#include <optional>
#include <string_view>

/**
 * 원본 큐브 파일(저장소 루트 기준 UTF-8 경로)을 디스크에서 읽어 IBL을 굽고 원본 옆 .ibl로 저장한다.
 * 끝날 때까지 돌아오지 않는다(4096 x 2048 .hdr, Debug에서 수 초). 실패하면 로그를 남기고 false이며 기존 .ibl은 그대로다.
 */
bool BakeEnvironmentFile(std::string_view sourceAssetPath);

/**
 * 원본 큐브 파일(저장소 루트 기준 UTF-8 경로)의 구운 환경 파일 상태를 디스크에서 확인한다.
 * 원본 전체를 읽고 해시하므로 매 프레임 부르지 않는다. 원본을 읽지 못하면 로그를 남기고 nullopt다.
 */
std::optional<BakedEnvironmentFileStatus> CheckBakedEnvironmentFile(std::string_view sourceAssetPath);
