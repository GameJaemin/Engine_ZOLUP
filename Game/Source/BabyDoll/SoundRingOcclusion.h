#pragma once

struct SceneRenderRequest;
struct Vector3;

// 기존 게임 화면 효과에 깊이로 가려진 사운드링을 합성한다.
void AppendSoundRingOcclusion(SceneRenderRequest &request, const Vector3 &center,
                              float radius, const Vector3 &color, float opacity,
                              int style);
