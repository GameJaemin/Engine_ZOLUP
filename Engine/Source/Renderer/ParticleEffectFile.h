#pragma once

#include "Renderer/ParticleEffect.h"

#include <filesystem>

/**
 * 절대 경로의 파티클 파일(.particle.json)을 읽고 검사한다. 파일에 없는 항목은 ParticleSettings의 기본값을 쓴다.
 * texture는 비어 있지 않은 경로 문자열이나 null이며, 텍스처 파일은 열지 않는다.
 * 모르는 항목, 같은 항목의 반복, 타입이 틀린 값, 범위 밖의 값(FindInvalidParticleField)이 있으면 로그를 남기고 outSettings를 유지한 채 false를 반환한다.
 */
bool ReadParticleEffectFile(const std::filesystem::path& absolutePath, ParticleSettings& outSettings);

/**
 * 모든 항목을 절대 경로의 파티클 파일로 쓴다. 항목 이름은 ReadParticleEffectFile과 같다.
 * 쓰지 못하면 로그를 남기고 false를 반환하며 기존 파일은 그대로다.
 */
bool WriteParticleEffectFile(const std::filesystem::path& absolutePath, const ParticleSettings& settings);
