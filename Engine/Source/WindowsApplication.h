#pragma once

#include "CursorMode.h"
#include "CursorShape.h"
#include "Input/FileDragState.h"
#include "Input/InputState.h"
#include "WindowMode.h"

#include <Windows.h>

#include <optional>
#include <vector>

class WindowsFileDropTarget;

/** 엔진보다 먼저 창 메시지를 보는 함수다. 엔진의 메시지 처리는 바꾸지 않는다. */
using WindowMessageHook = void (*)(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam);

/** 메인 스레드에서 생성, 초기화, 사용, 소멸하며, 자신이 만든 창과 창 클래스를 소유한다. */
class WindowsApplication
{
	// 생성과 소멸
public:
	WindowsApplication() = default;
	~WindowsApplication();

	WindowsApplication(const WindowsApplication&) = delete;
	WindowsApplication& operator=(const WindowsApplication&) = delete;
	WindowsApplication(WindowsApplication&&) = delete;
	WindowsApplication& operator=(WindowsApplication&&) = delete;

	/**
	 * 프로세스를 모니터별 화면 배율 인식으로 정해 모든 크기와 좌표를 실제 픽셀로 받게 한다. 그래서 프로세스의 첫 창보다 먼저 호출한다.
	 * 창 클래스를 등록하고 창을 만들어 initialWindowMode로 보인다. 그 모드를 적용하지 못하면 경고를 남기고 Windowed로 보인다.
	 * Windowed 창의 클라이언트 영역은 1280x720에 모니터 배율을 곱한 크기다.
	 * 이미 등록했거나 종료를 시작한 객체의 재호출은 실패한다.
	 * 호출한 스레드의 COM 방식을 STA로 정하므로, 같은 스레드에서 COM을 초기화하는 다른 코드보다 먼저 호출한다.
	 */
	bool Initialize(WindowMode initialWindowMode = WindowMode::Windowed);

	/**
	 * 창과 등록한 창 클래스를 정리한다. 창을 사용하는 렌더러를 먼저 해제하고 호출한다.
	 * 미초기화 상태와 반복 호출은 안전하다. 실패 시 false를 반환하고 남은 자원은 재호출로 정리할 수 있다.
	 * 호출 후 Initialize로 재사용하지 않는다. 소멸자도 이 함수를 호출한다.
	 */
	bool Shutdown();

private:
	bool Create(WindowMode initialWindowMode);

	// 창과 메시지
public:
	/**
	 * 대기 중인 메시지를 처리한다. 프레임당 한 번 호출하며 시작할 때 이전 프레임의 키 이벤트를 비운다.
	 * WM_QUIT을 받으면 outExitCode에 종료 코드를 저장하고 false를 반환한다.
	 * WM_CLOSE는 닫기 요청만 기록한다(TakeCloseRequest). 루프를 마친 호출자가 Shutdown으로 창을 파괴한다.
	 */
	bool ProcessMessages(int& outExitCode);

	/** 마지막 호출 뒤 창 닫기(WM_CLOSE)가 요청되었으면 true를 반환하고 기록을 비운다. */
	bool TakeCloseRequest();

	/**
	 * 소유한 창 핸들을 빌려주며 창이 없으면 nullptr이다.
	 * 초기화 실패 후 창 정리도 실패하면 핸들을 유지하고 소멸자에서 다시 정리한다.
	 * 창 파괴 또는 이 객체 소멸 후에는 빌린 핸들을 사용하지 않는다.
	 */
	HWND GetWindowHandle() const;

	/** 클라이언트 영역 크기를 조회한다. 실패하면 출력값을 유지한다. */
	bool GetClientSize(int& outWidth, int& outHeight) const;

	/**
	 * Windowed 창의 클라이언트 영역을 width x height 실제 픽셀로 바꾼다. 창의 왼쪽 위 위치를 유지하고, 작업 영역을 넘으면 안으로 옮긴다.
	 * 작업 영역보다 큰 창은 작업 영역 왼쪽 위에 붙이며 아래쪽이나 오른쪽이 작업 표시줄 뒤나 화면 밖으로 넘친다. 최대화 상태면 먼저 푼다.
	 * Windowed가 아니거나, 최소화 중이거나, 크기가 0 이하이거나, 클라이언트 크기가 모니터보다 크면 false이며 바꾸지 않는다.
	 */
	bool SetClientSize(int width, int height);

	/** 창이 있는 모니터의 전체 크기(작업 표시줄 포함)를 실제 픽셀로 조회한다. 창이 없거나 실패하면 false이며 출력값을 유지한다. */
	bool GetMonitorSize(int& outWidth, int& outHeight) const;

	/** 창이 있는 모니터가 지원하는 표시 모드의 크기를 실제 픽셀로 조회한다. 주사율과 색 깊이만 다른 같은 크기도 그대로 들어 있다. 창이 없거나 실패하면 false이며 출력은 비운다. */
	bool GetMonitorDisplayModes(std::vector<SIZE>& outModes) const;

	/** 창의 최소화 상태를 조회한다. 창이 없으면 false다. */
	bool IsMinimized() const;

	/** 창이 놓인 모니터의 화면 배율이다. 1이 100%(96 DPI), 1.5가 150%다. 창이 없으면 1이다. */
	float GetDpiScale() const;

	/**
	 * 창 모드를 바꾼다. WindowedFullscreen은 창이 있는 모니터 전체를 덮고, Windowed는 덮기 전의 위치, 크기, 최대화 상태로 되돌린다.
	 * 같은 모드의 반복 호출은 성공한다. 창이 없거나, 지원하지 않는 모드이거나, 바꾸기에 실패하면 false이며 지금 모드로 남는다.
	 */
	bool SetWindowMode(WindowMode mode);

	/** 지금 창 모드다. */
	WindowMode GetWindowMode() const;

	/**
	 * 창 메시지를 엔진보다 먼저 받을 함수를 지정한다. nullptr이면 해제한다. 메인 스레드에서 호출한다.
	 * 훅은 메시지를 보기만 하며, 엔진은 모든 메시지를 훅과 관계없이 처리한다.
	 */
	void SetMessageHook(WindowMessageHook hook);

	/**
	 * 탐색기에서 끌어온 파일을 이 창이 받을지 정한다. 기본은 받지 않는다. 창을 만든 뒤 메인 스레드에서 호출한다.
	 * 켜기에 실패하면 로그를 남기고 false를 반환하며 받지 않는 상태로 남는다. 같은 값의 반복 호출은 성공한다.
	 */
	bool SetFileDropEnabled(bool enabled);

	/** 창 위로 끌고 있는 파일의 상태를 읽기 전용으로 빌려준다. 이 객체가 살아 있는 동안 유효하며 ProcessMessages 호출 중에 갱신된다. */
	const FileDragState& GetFileDragState() const;

	/** 지금 커서 위치에 파일을 놓아도 되는지 알린다. 기본은 false이며, false인 동안 금지 커서를 보이고 놓아도 받지 않는다. */
	void SetFileDropAccepted(bool accepted);

private:
	static LRESULT CALLBACK WindowProc(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam);

	/** 드롭 대상의 창 등록을 해제하고 객체를 놓는다. 등록하지 않았으면 아무것도 하지 않는다. */
	void ReleaseFileDropTarget();

	/** 창이 있는 모니터의 작업 영역과, Windowed 스타일과 지금 배율의 테두리 두께(가로, 세로 합)를 구한다. 실패하면 로그를 남기고 false다. */
	bool GetWindowedFrameMetrics(RECT& outWorkRect, SIZE& outFrameSize) const;

private:
	HWND window = nullptr;
	HINSTANCE instance = nullptr;

	// 창 생성에 실패해도, 자신이 등록한 창 클래스는 소멸 시 해제한다.
	bool isWindowClassRegistered = false;
	// Shutdown을 시작했으면 true다. 창 파괴 시 종료 메시지를 다시 올리지 않고, Initialize 재호출을 막는다.
	bool shutdownStarted = false;
	// WM_CLOSE를 받으면 true다. TakeCloseRequest가 비운다. 닫을지는 호출자가 정한다.
	bool closeRequestPending = false;
	// 엔진보다 먼저 메시지를 받을 함수다. nullptr이면 호출하지 않는다.
	WindowMessageHook messageHook = nullptr;

	// SetWindowMode로 정한 지금 모드다.
	WindowMode windowMode = WindowMode::Windowed;
	// Windowed를 벗어나기 직전의 창 스타일이다. Windowed로 돌아올 때 되돌린다.
	LONG_PTR windowedStyle = 0;
	// Windowed를 벗어나기 직전의 위치, 크기, 최대화 상태다. Windowed로 돌아올 때 되돌린다.
	WINDOWPLACEMENT windowedPlacement = {};

	FileDragState fileDragState;
	// 앱이 SetFileDropAccepted로 정한 값이다. 드롭 대상이 참조로 읽는다.
	bool fileDropAccepted = false;
	// 창에 등록한 드롭 대상이다. 참조 하나를 갖고 있으며, 등록하지 않았으면 nullptr이다.
	WindowsFileDropTarget* fileDropTarget = nullptr;
	// Initialize에서 OleInitialize에 성공하면 true다. Shutdown이 OleUninitialize로 짝을 맞춘다.
	bool oleInitialized = false;

	// 입력
public:
	/**
	 * 창이 수집한 키 상태를 읽기 전용으로 빌려준다. 이 객체가 살아 있는 동안 유효하다.
	 * 상태는 ProcessMessages 호출 중에 갱신된다.
	 */
	const InputState& GetInputState() const;

	/**
	 * 커서 상태를 바꾼다. 메인 스레드에서 호출한다. 같은 상태의 반복 호출은 붙잡은 위치를 바꾸지 않는다.
	 * Captured는 포커스가 있고 최소화되지 않은 동안만 실제로 숨기고 붙잡으며, 그 밖에는 보이고 풀린다. 복귀하면 처음 붙잡은 위치에 다시 붙잡는다.
	 */
	void SetCursorMode(CursorMode mode);

	/**
	 * 클라이언트 영역에서 보일 커서 모양을 지정한다. 메인 스레드에서 호출한다.
	 * Captured 동안에는 모양과 관계없이 숨긴다. 기본값은 Arrow다.
	 */
	void SetCursorShape(CursorShape shape);

private:
	/** 생성된 창을 마우스 Raw Input 수신 대상으로 등록한다. */
	bool RegisterRawMouseInput();

	/** 등록을 해제한다. 미등록 상태의 반복 호출은 성공한다. */
	bool UnregisterRawMouseInput();

	/** 요청한 상태와 창의 포커스 및 최소화 상태에 따라 붙잡기를 적용하거나 푼다. */
	bool UpdateCursorClip();

	/** 붙잡은 위치를 1픽셀 사각형으로 제한해 커서가 움직이지 않게 한다. */
	bool ApplyCursorClip();

	/**
	 * 우리 창의 클라이언트 영역 또는 마우스 캡처 중인 커서에 표시 설정을 반영한다.
	 * forceVisible이 true면 요청한 상태를 바꾸지 않고 표시를 우선한다.
	 */
	void UpdateCursorVisibility(bool forceVisible = false);

private:
	InputState inputState;
	// 등록 성공 후 설정하고, 해제 성공 후 지운다.
	bool rawMouseInputRegistered{false};
	// 호출자가 요청한 상태이며 포커스 상실 또는 최소화 중에도 유지한다.
	CursorMode cursorMode = CursorMode::Visible;
	// Captured로 들어간 순간의 화면 좌표다. cursorMode가 Captured인 동안만 의미가 있다.
	POINT capturedCursorPosition = {};
	// 실제 붙잡기에 성공하면 설정하고, 해제에 성공하면 지운다.
	bool cursorClipped = false;
	// 커서를 보일 때 사용할 모양이다.
	CursorShape cursorShape = CursorShape::Arrow;
	// 원격 데스크톱, 펜 태블릿처럼 절대 좌표로 들어온 마지막 마우스 위치(화면 픽셀)다.
	// 비어 있으면 다음 절대 입력은 이동량 없이 기준점만 잡는다. 포커스를 잃으면 비운다.
	std::optional<POINT> lastAbsoluteMousePosition;
};

