#include "DisplaySettings.h"

#include "WindowsApplication.h"

namespace
{
	// Engine이 소유한 객체다. 창이 프로세스에 하나뿐이므로 하나만 둔다.
	DisplaySettings* instance = nullptr;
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
	return windowsApplication.GetMaxClientSize(outWidth, outHeight);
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
	// 너무 크거나 최소화 중이면 SetClientSize가 거절하고 지금 크기로 남는다. 값은 남겨 다음에 다시 시도한다.
	windowsApplication.SetClientSize(windowedWidth, windowedHeight);
}
