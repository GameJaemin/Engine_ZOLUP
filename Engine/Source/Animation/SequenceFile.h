#pragma once

#include <filesystem>

struct SequenceData;

/**
 * 절대 경로의 시퀀스 파일(.sequence.json)을 읽고 검사한다. 모르는 항목, 반복, 틀린 형식, SequenceData의 계약 위반은 실패다.
 * 컴포넌트, 필드, 클립 이름이 실제로 있는지는 연결할 객체를 알아야 하므로 여기서 보지 않는다.
 * 실패하면 이유를 로그로 남기고 outData를 바꾸지 않은 채 false를 반환한다.
 */
bool ReadSequenceFile(const std::filesystem::path& absolutePath, SequenceData& outData);
