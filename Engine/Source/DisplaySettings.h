#pragma once

#include "WindowMode.h"

class WindowsApplication;

/**
 * 게임 코드가 원하는 화면 출력 설정(창 모드, 창 모드 해상도)이다. Engine이 소유하고 창에 적용하며, 파일 저장은 하지 않는다(저장은 게임이 한다).
 * Engine이 있는 동안 Get은 항상 객체를 돌려주고 값은 언제나 저장된다. 실제 창에는 창을 가진 앱이 Engine::SetDisplaySettingsAllowed(true)로
 * 허용한 동안만 적용한다. 에디터는 허용하지 않으므로 에디터 Play에서는 값만 남고 에디터 창은 바뀌지 않는다.
 * 메인 스레드에서 사용한다.
 */
class DisplaySettings
{
public:
	explicit DisplaySettings(WindowsApplication& windowsApplication);
	~DisplaySettings();

	DisplaySettings(const DisplaySettings&) = delete;
	DisplaySettings& operator=(const DisplaySettings&) = delete;

	/** Engine이 없으면 nullptr다. */
	static DisplaySettings* Get();

	/**
	 * 창 모드를 바꾼다. Windowed가 되면 정한 창 모드 해상도를 적용한다. 지금과 같은 모드면 아무것도 하지 않는다.
	 * 창 적용이 허용되지 않았거나, 지원하지 않는 모드(Fullscreen)이거나, 바꾸기에 실패하면 false이며 지금 모드로 남는다.
	 */
	bool SetWindowMode(WindowMode mode);
	WindowMode GetWindowMode() const;

	/**
	 * 창 모드 해상도(클라이언트 크기, 실제 픽셀)를 정한다. 0 이하이면 크기를 바꾸지 않는다. 지금 값과 같으면 아무것도 하지 않는다.
	 * 창 적용이 허용되어 있고 지금 Windowed면 바로 적용하고, 아니면 다음에 Windowed가 될 때 적용한다. 작업 영역보다 크면 적용하지 않고 값만 남긴다.
	 */
	void SetWindowedResolution(int width, int height);

	/** 창 모드로 쓸 수 있는 가장 큰 해상도를 실제 픽셀로 조회한다. 테두리 없는 전체 화면 중에도 쓸 수 있다. 실패하면 false이며 출력값을 유지한다. */
	bool GetMaxWindowedResolution(int& outWidth, int& outHeight) const;

private:
	friend class Engine;

	/** 값을 실제 창에 적용할지 정한다. */
	void SetAllowed(bool allowed);
	/** 허용 여부와 상관없이 창 모드를 바꾼다. Engine::SetWindowMode(F11 등 앱의 전환)가 부른다. 해상도 적용은 허용된 동안만 한다. */
	bool ChangeWindowMode(WindowMode mode);
	/** 창 적용이 허용되어 있고 지금 Windowed일 때 정한 해상도가 있으면 적용한다. */
	void ApplyWindowedResolution();

	// Engine에서 이 객체보다 먼저 선언되어 더 오래 산다.
	WindowsApplication& windowsApplication;
	// true인 동안만 값을 창에 적용한다.
	bool isAllowed = false;
	// 0이면 정한 해상도가 없어 창 크기를 바꾸지 않는다.
	int windowedWidth = 0;
	int windowedHeight = 0;
};
