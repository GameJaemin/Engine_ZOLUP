#pragma once

#include "WindowMode.h"

#include <vector>

class WindowsApplication;

/** 해상도 한 개다. 실제 픽셀이며, 창 모드에서는 클라이언트 크기다. */
struct ScreenResolution
{
	int width = 0;
	int height = 0;
};

/**
 * 게임 코드가 원하는 화면 출력 설정(창 모드, 창 모드 해상도, 밝기 감마, 수직 동기화)이다. Engine이 소유하고 창에 적용하며, 파일 저장은 하지 않는다(저장은 게임이 한다).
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
	 * 창 적용이 허용되어 있고 지금 Windowed면 바로 적용하고, 아니면 다음에 Windowed가 될 때 적용한다. 모니터보다 크면 적용하지 않고 값만 남긴다.
	 */
	void SetWindowedResolution(int width, int height);

	/** 창 모드로 쓸 수 있는 가장 큰 해상도(창이 있는 모니터 크기)를 실제 픽셀로 조회한다. 작업 영역보다 크면 작업 표시줄에 가려진 채 적용된다. 실패하면 false이며 출력값을 유지한다. */
	bool GetMaxWindowedResolution(int& outWidth, int& outHeight) const;

	/**
	 * 지금 모니터 크기에 맞춘 창 모드 해상도를 돌려준다(Unreal GetConvenientWindowedResolutions와 같은 계산).
	 * 모니터 긴 변의 1/2, 2/3, 3/4, 5/6 배율마다 16:9, 16:10, 4:3 순서로 넣으며, 1280x720 이상이고 모니터보다 작은 것만 둔다.
	 * 실패하면 false이며 출력은 비운다.
	 */
	bool GetWindowedResolutions(std::vector<ScreenResolution>& outResolutions) const;

	/**
	 * 창이 있는 모니터가 지원하는 해상도를 작은 것부터 중복 없이 돌려준다(Unreal GetSupportedFullscreenResolutions와 같은 목록).
	 * 세로 720 미만은 빼고, 남는 것이 없으면 가장 큰 것만 둔다. 창 모드 메뉴는 GetMaxWindowedResolution보다 큰 것을 걸러 쓴다. 실패하면 false이며 출력은 비운다.
	 */
	bool GetSupportedResolutions(std::vector<ScreenResolution>& outResolutions) const;

	/**
	 * 화면 밝기 보정 감마를 정한다. 1이면 그대로이고 클수록 어두운 부분이 밝아진다. 검은색과 흰색은 바뀌지 않는다.
	 * 창 적용 허용과 상관없이 게임 카메라 시점(SceneView::usesDisplayGamma)에 다음 프레임부터 적용한다.
	 * MinDisplayGamma~MaxDisplayGamma 밖이거나 유한하지 않으면 false이며 값을 유지한다.
	 */
	bool SetDisplayGamma(float gamma);
	float GetDisplayGamma() const { return displayGamma; }

	static constexpr float MinDisplayGamma = 0.5f;
	static constexpr float MaxDisplayGamma = 1.5f;

	/** 수직 동기화를 켤지 정한다. 기본은 꺼짐이다. 창 적용이 허용된 동안 다음 프레임의 화면 출력부터 적용하고, 허용되지 않으면 값만 남고 꺼진 채로 그린다. */
	void SetVSyncEnabled(bool enabled) { vsyncEnabled = enabled; }
	bool IsVSyncEnabled() const { return vsyncEnabled; }

private:
	friend class Engine;

	/** 값을 실제 창에 적용할지 정한다. */
	void SetAllowed(bool allowed);
	/** 허용 여부와 상관없이 창 모드를 바꾼다. Engine::SetWindowMode(F11 등 앱의 전환)가 부른다. 해상도 적용은 허용된 동안만 한다. */
	bool ChangeWindowMode(WindowMode mode);
	/** 창 적용이 허용되어 있고 지금 Windowed일 때 정한 해상도가 있으면 적용한다. */
	void ApplyWindowedResolution();
	/** 이번 프레임 렌더러에 줄 수직 동기화 값이다. 허용되지 않았으면(에디터) 저장값과 상관없이 false다. Engine이 매 프레임 부른다. */
	bool ShouldPresentWithVSync() const { return isAllowed && vsyncEnabled; }

	// Engine에서 이 객체보다 먼저 선언되어 더 오래 산다.
	WindowsApplication& windowsApplication;
	// true인 동안만 값을 창에 적용한다.
	bool isAllowed = false;
	// 0이면 정한 해상도가 없어 창 크기를 바꾸지 않는다.
	int windowedWidth = 0;
	int windowedHeight = 0;
	// 톤맵 뒤 0~1 색에 pow(색, 1 / displayGamma)로 적용한다.
	float displayGamma = 1.0f;
	// 게임 코드가 원하는 값이다. 실제 적용은 ShouldPresentWithVSync가 정한다.
	bool vsyncEnabled = false;
};
