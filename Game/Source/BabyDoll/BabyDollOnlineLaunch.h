#pragma once

#include <string>

struct BabyDollOnlineLaunch
{
	bool host = false;
	bool join = false;
	std::string address = "127.0.0.1";
	// 자동 시험: 두 창이 봇 입력으로 걷고 보며 해시 비교 결과를 로그에 남긴 뒤 종료한다.
	bool autoTest = false;
	float autoTestSeconds = 45.0f;
	bool v4Scenario = false, expectReject = false, mismatch = false;
};
