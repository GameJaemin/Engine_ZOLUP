#pragma once

#include <string>
#include <vector>

struct CameraViewInfo;
struct Vector3;

// 기존 게임 화면 효과에 깊이로 가려진 사운드링을 합성한다. shaderPath와
// parameters는 세션 카메라의 단일 후처리 패스 값이며, 비어 있으면 추격 효과
// 셰이더를 0 값으로 채운 뒤 덧붙인다. view는 그 카메라의 이번 프레임 시점이다.
void AppendSoundRingOcclusion(std::string &shaderPath, std::vector<float> &parameters,
                              const CameraViewInfo &view, const Vector3 &center,
                              float radius, const Vector3 &color, float opacity,
                              int style);
