#include "DisplaySettings.h"

#include "WindowsApplication.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
	// Engine이 소유한 객체다. 창이 프로세스에 하나뿐이므로 하나만 둔다.
	DisplaySettings* instance = nullptr;

	// Unreal GenerateConvenientWindowedResolutions와 같은 값이다. 모니터 긴 변에 곱할 배율과 세로/가로 비율(9/16, 10/16, 12/16)이다.
	constexpr float Scales[] = { 3.0f / 6.0f, 4.0f / 6.0f, 4.5f / 6.0f, 5.0f / 6.0f };
	constexpr float Ratios[] = { 9.0f / 16.0f, 10.0f / 16.0f, 12.0f / 16.0f };
	// 이보다 작으면 게임 UI가 화면에 다 들어가지 않는다.
	constexpr int MinWidth = 1280;
	constexpr int MinHeight = 720;
}

DisplaySettings::DisplaySettings(WindowsApplication& windowsApplication)
	: windowsApplication(windowsApplication)
{
	instance = this;
}

DisplaySettings::~DisplaySettings()
{
	if (instance == this) { instance = nullptr; }
}

DisplaySettings* DisplaySettings::Get()
{
	return instance;
}

bool DisplaySettings::SetWindowMode(WindowMode mode)
{
	// 에디터 창처럼 게임 화면이 아닌 창은 게임 코드가 바꾸지 않는다.
	if (!isAllowed) { return false; }
	return ChangeWindowMode(mode);
}

WindowMode DisplaySettings::GetWindowMode() const
{
	return windowsApplication.GetWindowMode();
}

void DisplaySettings::SetWindowedResolution(int width, int height)
{
	const bool hasSize = width > 0 && height > 0;
	const int newWidth = hasSize ? width : 0;
	const int newHeight = hasSize ? height : 0;
	// 같은 값이면 사용자가 손으로 바꾼 창 크기를 되돌리지 않도록 다시 적용하지 않는다.
	if (newWidth == windowedWidth && newHeight == windowedHeight) { return; }

	windowedWidth = newWidth;
	windowedHeight = newHeight;
	ApplyWindowedResolution();
}

bool DisplaySettings::GetMaxWindowedResolution(int& outWidth, int& outHeight) const
{
	return windowsApplication.GetMonitorSize(outWidth, outHeight);
}

bool DisplaySettings::GetWindowedResolutions(std::vector<ScreenResolution>& outResolutions) const
{
	outResolutions.clear();
	int monitorWidth = 0, monitorHeight = 0;
	if (!windowsApplication.GetMonitorSize(monitorWidth, monitorHeight)) { return false; }

	// 세로 모니터는 높이를 기준으로 만든다.
	const bool isPortrait = monitorWidth < monitorHeight;
	for (const float scale : Scales)
	{
		for (const float ratio : Ratios)
		{
			// Unreal처럼 긴 변은 반올림하고 짧은 변은 소수점 아래를 잘라 낸다.
			ScreenResolution resolution;
			if (isPortrait)
			{
				resolution.height = static_cast<int>(std::lround(monitorHeight * scale));
				resolution.width = static_cast<int>(resolution.height * ratio);
			}
			else
			{
				resolution.width = static_cast<int>(std::lround(monitorWidth * scale));
				resolution.height = static_cast<int>(resolution.width * ratio);
			}
			// Unreal과 같이 모니터보다 작은 크기만 둔다.
			if (resolution.width < monitorWidth && resolution.height < monitorHeight && resolution.width >= MinWidth && resolution.height >= MinHeight)
			{
				outResolutions.push_back(resolution);
			}
		}
	}

	// 남은 것이 없으면 Unreal과 같이 최소 크기, 그것도 크면 모니터의 5/6 크기를 둔다.
	if (outResolutions.empty())
	{
		if (monitorWidth > MinWidth && monitorHeight > MinHeight) { outResolutions.push_back({ MinWidth, MinHeight }); }
		else { outResolutions.push_back({ static_cast<int>(monitorWidth * Scales[3]), static_cast<int>(monitorHeight * Scales[3]) }); }
	}
	return true;
}

bool DisplaySettings::GetSupportedResolutions(std::vector<ScreenResolution>& outResolutions) const
{
	outResolutions.clear();
	std::vector<SIZE> modes;
	if (!windowsApplication.GetMonitorDisplayModes(modes)) { return false; }

	for (const SIZE& mode : modes)
	{
		outResolutions.push_back({ static_cast<int>(mode.cx), static_cast<int>(mode.cy) });
	}
	// 가로, 세로 순으로 정렬하고 주사율이나 색 깊이만 다른 같은 크기를 하나로 합친다.
	std::sort(outResolutions.begin(), outResolutions.end(), [](const ScreenResolution& a, const ScreenResolution& b)
		{ return a.width != b.width ? a.width < b.width : a.height < b.height; });
	outResolutions.erase(std::unique(outResolutions.begin(), outResolutions.end(), [](const ScreenResolution& a, const ScreenResolution& b)
		{ return a.width == b.width && a.height == b.height; }), outResolutions.end());

	// 세로 720 미만은 게임 UI가 다 들어가지 않는다. 모두 작으면 Unreal과 같이 가장 큰 것만 남긴다.
	std::vector<ScreenResolution> tallEnough;
	for (const ScreenResolution& resolution : outResolutions)
	{
		if (resolution.height >= MinHeight) { tallEnough.push_back(resolution); }
	}
	if (!tallEnough.empty()) { outResolutions = std::move(tallEnough); }
	else { outResolutions.erase(outResolutions.begin(), outResolutions.end() - 1); }
	return true;
}

bool DisplaySettings::SetDisplayGamma(float gamma)
{
	if (!std::isfinite(gamma) || gamma < MinDisplayGamma || gamma > MaxDisplayGamma) { return false; }
	displayGamma = gamma;
	return true;
}

void DisplaySettings::SetAllowed(bool allowed)
{
	isAllowed = allowed;
}

bool DisplaySettings::ChangeWindowMode(WindowMode mode)
{
	// 같은 모드에서 해상도를 다시 적용하면 사용자가 손으로 바꾼 창 크기가 되돌아가므로 건너뛴다.
	if (mode == windowsApplication.GetWindowMode()) { return true; }
	if (!windowsApplication.SetWindowMode(mode)) { return false; }

	// 이전 위치와 크기를 되돌린 뒤 정한 해상도를 적용한다. 적용에 실패해도 모드는 바뀌었으므로 성공이다.
	ApplyWindowedResolution();
	return true;
}

void DisplaySettings::ApplyWindowedResolution()
{
	// 에디터 Play에서 게임 메뉴가 정한 값이 에디터 창 크기를 바꾸지 않게 한다.
	if (!isAllowed || windowedWidth <= 0 || windowsApplication.GetWindowMode() != WindowMode::Windowed) { return; }
	// 모니터보다 크거나 최소화 중이면 SetClientSize가 거절하고 지금 크기로 남는다. 값은 남겨 다음에 다시 시도한다.
	windowsApplication.SetClientSize(windowedWidth, windowedHeight);
}
