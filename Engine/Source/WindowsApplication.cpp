#include "WindowsApplication.h"

#include "Core/Log.h"
#include "Input/Key.h"
#include "WindowsFileDropTarget.h"

#include <Windowsx.h>

// Windowsx.h의 매크로가 WindowsApplication::IsMinimized 정의를 바꾸지 않도록 한다.
#undef IsMinimized

#include <algorithm>
#include <cstdio>
#include <utility>

namespace
{
	constexpr wchar_t WindowClassName[] = L"SeonEngineWindow";

	/** 다른 Windows 호출이 오류 번호를 바꾸기 전에 받은 값으로 출력한다. */
	void LogWindowsError(const char* operation, DWORD errorCode)
	{
		char message[160] = {};
		std::snprintf(message, sizeof(message), "%s failed. Windows error: %lu", operation, static_cast<unsigned long>(errorCode));
		Log::Write(LogLevel::Error, "WindowsApplication", message);
	}

	/** COM과 OLE 호출의 실패 값을 찾아보기 쉬운 16진수로 출력한다. */
	void LogHResult(const char* operation, HRESULT result)
	{
		char message[160] = {};
		std::snprintf(message, sizeof(message), "%s failed. HRESULT: 0x%08lX", operation, static_cast<unsigned long>(result));
		Log::Write(LogLevel::Error, "WindowsApplication", message);
	}

	static_assert(static_cast<int>(Key::Z) - static_cast<int>(Key::A) == 'Z' - 'A', "A부터 Z까지 Key 값이 연속해야 한다.");
	static_assert(static_cast<int>(Key::Number9) - static_cast<int>(Key::Number0) == '9' - '0', "Number0부터 Number9까지 Key 값이 연속해야 한다.");

	/** 지원하지 않는 가상 키는 Key::Unknown으로 바꾼다. 왼쪽과 오른쪽 수정 키는 구분하지 않는다. */
	Key TranslateKey(WPARAM virtualKey)
	{
		// Windows의 문자와 숫자 가상 키 코드는 ASCII 대문자와 숫자 코드와 같다.
		if (virtualKey >= 'A' && virtualKey <= 'Z')
		{
			return static_cast<Key>(static_cast<int>(Key::A) + static_cast<int>(virtualKey - 'A'));
		}

		if (virtualKey >= '0' && virtualKey <= '9')
		{
			return static_cast<Key>(static_cast<int>(Key::Number0) + static_cast<int>(virtualKey - '0'));
		}

		switch (virtualKey)
		{
		case VK_SPACE:
			return Key::Space;
		case VK_RETURN:
			return Key::Enter;
		case VK_ESCAPE:
			return Key::Escape;
		case VK_TAB:
			return Key::Tab;
		case VK_OEM_PERIOD:
			return Key::Period;
		case VK_SHIFT:
			return Key::Shift;
		case VK_CONTROL:
			return Key::Control;
		case VK_MENU:
			return Key::Alt;
		case VK_UP:
			return Key::Up;
		case VK_DOWN:
			return Key::Down;
		case VK_LEFT:
			return Key::Left;
		case VK_RIGHT:
			return Key::Right;
		default:
			return Key::Unknown;
		}
	}

	/**
	 * 키 메시지의 가상 키 코드를 돌려준다. 입력기(IME)가 키를 가로채 VK_PROCESSKEY로 오면
	 * lParam의 스캔 코드(16~23비트)와 확장 비트(24비트)로 실제 키를 다시 구한다.
	 * 한글 입력기가 켜져 있어도 게임 키(글자, 숫자)를 잃지 않기 위해서다.
	 */
	WPARAM ResolveVirtualKey(WPARAM virtualKey, LPARAM lParam)
	{
		if (virtualKey != VK_PROCESSKEY) { return virtualKey; }

		const UINT scanCode = (static_cast<UINT>(lParam) >> 16) & 0xFFU;
		const bool isExtended = (static_cast<UINT>(lParam) & (1U << 24)) != 0;
		const UINT resolved = MapVirtualKeyW(isExtended ? (0xE000U | scanCode) : scanCode, MAPVK_VSC_TO_VK_EX);
		// 좌우 구분 코드는 TranslateKey가 받는 공통 코드로 바꾼다.
		switch (resolved)
		{
		case VK_LSHIFT:
		case VK_RSHIFT:
			return VK_SHIFT;
		case VK_LCONTROL:
		case VK_RCONTROL:
			return VK_CONTROL;
		case VK_LMENU:
		case VK_RMENU:
			return VK_MENU;
		default:
			return resolved;
		}
	}

	void RecordMouseButton(HWND windowHandle, InputState& inputState, Key button, bool isPressed)
	{
		if (isPressed)
		{
			inputState.PressKey(button);
			// 커서가 창 밖에서 버튼을 떼어도 이 창이 메시지를 받도록 한다.
			if (GetCapture() != windowHandle) { SetCapture(windowHandle); }
			return;
		}

		inputState.ReleaseKey(button);
		if (inputState.IsKeyDown(Key::MouseLeft) || inputState.IsKeyDown(Key::MouseRight) || inputState.IsKeyDown(Key::MouseMiddle)) { return; }
		if (GetCapture() == windowHandle) { ReleaseCapture(); }
	}

	void RecordMouseMove(HWND windowHandle, InputState& inputState, LPARAM lParam)
	{
		if (GetFocus() != windowHandle) { return; }

		const int x = GET_X_LPARAM(lParam);
		const int y = GET_Y_LPARAM(lParam);
		RECT clientRect = {};
		// 마우스 캡처 중에는 클라이언트 영역 밖 좌표도 받을 수 있다.
		if (!GetClientRect(windowHandle, &clientRect) || !PtInRect(&clientRect, POINT{ x, y }))
		{
			inputState.InvalidateMousePosition();
			return;
		}

		if (!inputState.GetMousePosition().has_value())
		{
			// 창을 처음 추적하거나 포커스 복귀 또는 창 재진입 후 다시 추적한다.
			TRACKMOUSEEVENT tracking = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, windowHandle, 0 };
			if (!TrackMouseEvent(&tracking)) { return; }
		}

		inputState.RecordMousePosition(x, y);
	}

	/** Raw Input의 절대 좌표(0~65535)를 화면 픽셀 좌표로 바꾼다. */
	POINT ToScreenPixel(const RAWMOUSE& mouse)
	{
		const bool virtualDesktop = (mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
		const LONG left = virtualDesktop ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0;
		const LONG top = virtualDesktop ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;
		const LONGLONG width = GetSystemMetrics(virtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
		const LONGLONG height = GetSystemMetrics(virtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);

		return POINT{ static_cast<LONG>(mouse.lLastX * width / 65535) + left, static_cast<LONG>(mouse.lLastY * height / 65535) + top };
	}

	/**
	 * 포커스가 있는 창의 마우스 이동량을 기록한다.
	 * 절대 좌표 입력은 lastAbsolutePosition과의 차이를 이동량으로 쓰고, 그 위치를 다음 기준으로 저장한다.
	 */
	void RecordRawMouseInput(HWND windowHandle, InputState& inputState, std::optional<POINT>& lastAbsolutePosition, LPARAM lParam)
	{
		if (GetFocus() != windowHandle) { return; }

		RAWINPUT rawInput{};
		UINT dataSize = static_cast<UINT>(sizeof(rawInput));

		const UINT bytesRead = GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &rawInput, &dataSize, static_cast<UINT>(sizeof(RAWINPUTHEADER)));
		if (bytesRead == static_cast<UINT>(-1))
		{
			LogWindowsError("GetRawInputData", GetLastError());
			return;
		}

		if (rawInput.header.dwType != RIM_TYPEMOUSE) { return; }

		const RAWMOUSE& mouse = rawInput.data.mouse;

		// 원격 데스크톱과 펜 태블릿은 절대 좌표를 보낸다. 직전 위치와의 차이를 이동량으로 쓴다.
		if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0)
		{
			const POINT position = ToScreenPixel(mouse);
			if (lastAbsolutePosition.has_value())
			{
				inputState.AddRawMouseDelta(position.x - lastAbsolutePosition->x, position.y - lastAbsolutePosition->y);
			}
			lastAbsolutePosition = position;
			return;
		}

		inputState.AddRawMouseDelta(static_cast<int>(mouse.lLastX), static_cast<int>(mouse.lLastY));
	}

	/**
	 * 키, 마우스 버튼, 이동, 휠 및 입력 해제 메시지를 입력 상태에 기록한다.
	 * Alt와 함께 누른 키는 WM_SYSKEYDOWN으로 들어오므로 일반 키 메시지와 같이 기록한다.
	 * 창 프로시저는 Windows가 호출하므로 예외가 그 밖으로 나가지 않게 noexcept로 둔다.
	 * 이벤트 목록 할당에 실패하면 std::terminate로 프로그램을 종료한다.
	 */
	void RecordInputMessage(HWND windowHandle, InputState& inputState, std::optional<POINT>& lastAbsolutePosition, UINT message, WPARAM wParam, LPARAM lParam) noexcept
	{
		switch (message)
		{
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
			inputState.PressKey(TranslateKey(ResolveVirtualKey(wParam, lParam)));
			break;
		case WM_KEYUP:
		case WM_SYSKEYUP:
			inputState.ReleaseKey(TranslateKey(ResolveVirtualKey(wParam, lParam)));
			break;
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
			RecordMouseButton(windowHandle, inputState, Key::MouseLeft, message == WM_LBUTTONDOWN);
			break;
		case WM_RBUTTONDOWN:
		case WM_RBUTTONUP:
			RecordMouseButton(windowHandle, inputState, Key::MouseRight, message == WM_RBUTTONDOWN);
			break;
		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
			RecordMouseButton(windowHandle, inputState, Key::MouseMiddle, message == WM_MBUTTONDOWN);
			break;
		case WM_MOUSEMOVE:
			RecordMouseMove(windowHandle, inputState, lParam);
			break;
		case WM_INPUT:
			RecordRawMouseInput(windowHandle, inputState, lastAbsolutePosition, lParam);
			break;
		case WM_MOUSELEAVE:
			inputState.InvalidateMousePosition();
			break;
		case WM_MOUSEWHEEL:
			if (GetFocus() == windowHandle)
			{
				const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
				inputState.AddMouseWheelDelta(delta);
			}
			break;
		case WM_KILLFOCUS:
			inputState.ReleaseAllKeys();
			inputState.ResetMouseInput();
			// 돌아왔을 때 첫 절대 입력이 큰 이동량이 되지 않게 기준점을 비운다.
			lastAbsolutePosition.reset();
			if (GetCapture() == windowHandle) { ReleaseCapture(); }
			break;
		case WM_CAPTURECHANGED:
			// 먼저 해제한 버튼은 ReleaseKey에서 무시하므로 뗌 이벤트가 중복되지 않는다.
			inputState.ReleaseKey(Key::MouseLeft);
			inputState.ReleaseKey(Key::MouseRight);
			inputState.ReleaseKey(Key::MouseMiddle);
			break;
		default:
			break;
		}
	}

	/** 엔진 커서 모양을 Windows 시스템 커서 이름으로 바꾼다. */
	LPCWSTR ToSystemCursorName(CursorShape shape)
	{
		switch (shape)
		{
		case CursorShape::TextInput:  return IDC_IBEAM;
		case CursorShape::ResizeAll:  return IDC_SIZEALL;
		case CursorShape::ResizeNS:   return IDC_SIZENS;
		case CursorShape::ResizeEW:   return IDC_SIZEWE;
		case CursorShape::ResizeNESW: return IDC_SIZENESW;
		case CursorShape::ResizeNWSE: return IDC_SIZENWSE;
		case CursorShape::Hand:       return IDC_HAND;
		case CursorShape::Wait:       return IDC_WAIT;
		case CursorShape::Progress:   return IDC_APPSTARTING;
		case CursorShape::NotAllowed: return IDC_NO;
		case CursorShape::Arrow:
		default:                      return IDC_ARROW;
		}
	}
}

WindowsApplication::~WindowsApplication()
{
	Shutdown();
}

bool WindowsApplication::Initialize(WindowMode initialWindowMode)
{
	if (shutdownStarted) { return false; }

	// 화면 배율이 100%가 아닌 모니터에서 Windows가 작게 그린 화면을 늘이지 않고 엔진이 실제 픽셀로 그리게 한다.
	// 프로세스의 첫 창을 만들기 전에만 바꿀 수 있다. 실패해도 배율 모니터에서 흐려질 뿐 동작은 같으므로 계속한다.
	if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
	{
		LogWindowsError("SetProcessDpiAwarenessContext", GetLastError());
	}

	// 이 스레드의 COM 방식은 처음 정한 것으로 고정되므로 창을 만들기 전에 먼저 잡는다.
	// 실패해도 창과 입력은 쓸 수 있으므로 계속하고, 파일 드롭만 쓰지 못한다.
	const HRESULT oleResult = OleInitialize(nullptr);
	if (SUCCEEDED(oleResult))
	{
		oleInitialized = true;
	}
	else
	{
		LogHResult("OleInitialize", oleResult);
	}

	if (!Create(initialWindowMode)) { return false; }

	return RegisterRawMouseInput();
}

bool WindowsApplication::Shutdown()
{
	shutdownStarted = true;

	cursorMode = CursorMode::Visible;
	UpdateCursorVisibility();
	const bool cursorReleased = UpdateCursorClip();
	const bool rawInputUnregistered = UnregisterRawMouseInput();

	// 창을 파괴하기 전에 드롭 대상 등록을 해제한다.
	ReleaseFileDropTarget();

	if (window != nullptr)
	{
		if (!DestroyWindow(window))
		{
			LogWindowsError("DestroyWindow", GetLastError());
			return false;
		}
		// 초기화 중 객체 연결에 실패한 창도 파괴 성공 후 핸들을 비운다.
		window = nullptr;
	}

	if (isWindowClassRegistered)
	{
		if (!UnregisterClassW(WindowClassName, instance))
		{
			LogWindowsError("UnregisterClassW", GetLastError());
			return false;
		}
		isWindowClassRegistered = false;
	}

	if (oleInitialized)
	{
		OleUninitialize();
		oleInitialized = false;
	}

	return cursorReleased && rawInputUnregistered;
}

bool WindowsApplication::Create(WindowMode initialWindowMode)
{
	// ----------
	// 창 클래스 등록
	// ----------
	if (isWindowClassRegistered)
	{
		Log::Write(LogLevel::Error, "WindowsApplication", "Initialize failed: window class is already registered.");
		return false;
	}

	instance = GetModuleHandleW(nullptr);
	if (instance == nullptr)
	{
		LogWindowsError("GetModuleHandleW", GetLastError());
		return false;
	}

	WNDCLASSEXW windowClass = {};
	windowClass.cbSize = sizeof(windowClass);
	windowClass.style = CS_HREDRAW | CS_VREDRAW;
	windowClass.lpfnWndProc = WindowProc;
	windowClass.hInstance = instance;
	windowClass.lpszClassName = WindowClassName;
	windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);

	if (RegisterClassExW(&windowClass) == 0)
	{
		LogWindowsError("RegisterClassExW", GetLastError());
		return false;
	}

	isWindowClassRegistered = true;

	// ----------
	// 창 생성
	// ----------
	const DWORD windowStyle = WS_OVERLAPPEDWINDOW;
	const DWORD windowExStyle = 0;

	// 처음 창의 클라이언트 영역 크기다. 배율 100% 기준이며 아래에서 창이 놓인 모니터의 배율을 곱한다.
	constexpr int defaultClientWidth = 1280;
	constexpr int defaultClientHeight = 720;
	window = CreateWindowExW(windowExStyle, WindowClassName, L"SeonEngine", windowStyle, CW_USEDEFAULT, CW_USEDEFAULT, defaultClientWidth, defaultClientHeight, nullptr, nullptr, instance, nullptr);
	if (window == nullptr)
	{
		LogWindowsError("CreateWindowExW", GetLastError());
		return false;
	}

	// ----------
	// 창과 소유 객체 연결 및 표시
	// ----------
	// 창 생성이 끝난 뒤, 이후 메시지에서 소유 객체를 찾을 수 있도록 연결한다.
	SetLastError(ERROR_SUCCESS);
	const LONG_PTR previousData = SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
	const DWORD connectionError = GetLastError();
	if (previousData == 0 && connectionError != ERROR_SUCCESS)
	{
		LogWindowsError("SetWindowLongPtrW", connectionError);
		// 연결되지 않은 창이므로 파괴 성공 시 여기서 직접 핸들을 비운다.
		if (DestroyWindow(window))
		{
			window = nullptr;
		}
		else
		{
			// 핸들을 유지해 소멸자에서 다시 정리한다.
			LogWindowsError("DestroyWindow", GetLastError());
		}
		return false;
	}

	// 창이 놓인 모니터의 배율은 창을 만든 뒤에 알 수 있으므로, 보이기 전에 클라이언트 영역을 배율에 맞춘 크기로 다시 정한다.
	// 실패하면 만든 크기로 남을 뿐이므로 계속한다.
	const UINT windowDpi = GetDpiForWindow(window);
	RECT windowRect = { 0, 0, MulDiv(defaultClientWidth, windowDpi, USER_DEFAULT_SCREEN_DPI), MulDiv(defaultClientHeight, windowDpi, USER_DEFAULT_SCREEN_DPI) };
	if (!AdjustWindowRectExForDpi(&windowRect, windowStyle, FALSE, windowExStyle, windowDpi) ||
		!SetWindowPos(window, nullptr, 0, 0, windowRect.right - windowRect.left, windowRect.bottom - windowRect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
	{
		LogWindowsError("Initial window size", GetLastError());
	}

	// 보이기 전에 모드를 맞춰, 보통 창이 먼저 보였다가 바뀌지 않게 한다.
	if (!SetWindowMode(initialWindowMode))
	{
		Log::Write(LogLevel::Warning, "WindowsApplication", "Initial window mode is unavailable. Starting windowed.");
	}

	ShowWindow(window, SW_SHOW);

	return true;
}

bool WindowsApplication::ProcessMessages(int& outExitCode)
{
	inputState.ClearFrameEvents();

	// 놓인 파일은 한 프레임 동안만 보인다.
	if (fileDragState.wasDropped)
	{
		fileDragState.wasDropped = false;
		fileDragState.paths.clear();
	}

	MSG message = {};

	while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
	{
		if (message.message == WM_QUIT)
		{
			outExitCode = static_cast<int>(message.wParam);
			return false;
		}

		TranslateMessage(&message);
		DispatchMessageW(&message);
	}

	return true;
}

bool WindowsApplication::TakeCloseRequest()
{
	return std::exchange(closeRequestPending, false);
}

HWND WindowsApplication::GetWindowHandle() const
{
	return window;
}

bool WindowsApplication::GetClientSize(int& outWidth, int& outHeight) const
{
	if (window == nullptr) { return false; }

	RECT clientRect = {};
	if (!GetClientRect(window, &clientRect)) { return false; }

	outWidth = clientRect.right - clientRect.left;
	outHeight = clientRect.bottom - clientRect.top;
	return true;
}

bool WindowsApplication::GetWindowedFrameMetrics(RECT& outWorkRect, SIZE& outFrameSize) const
{
	MONITORINFO monitorInfo = { sizeof(monitorInfo) };
	if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitorInfo))
	{
		LogWindowsError("GetMonitorInfoW", GetLastError());
		return false;
	}

	// 테두리 없는 전체 화면 중에는 지금 스타일에 테두리가 없으므로 Windowed로 돌아갈 때의 스타일로 계산한다.
	const DWORD style = static_cast<DWORD>(windowMode == WindowMode::Windowed ? GetWindowLongPtrW(window, GWL_STYLE) : windowedStyle);
	const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
	// 빈 사각형을 넓히면 테두리 두께만 남는다.
	RECT frameRect = {};
	if (!AdjustWindowRectExForDpi(&frameRect, style, FALSE, exStyle, GetDpiForWindow(window)))
	{
		LogWindowsError("AdjustWindowRectExForDpi", GetLastError());
		return false;
	}

	outWorkRect = monitorInfo.rcWork;
	outFrameSize = { frameRect.right - frameRect.left, frameRect.bottom - frameRect.top };
	return true;
}

bool WindowsApplication::GetMonitorSize(int& outWidth, int& outHeight) const
{
	if (window == nullptr) { return false; }

	MONITORINFO monitorInfo = { sizeof(monitorInfo) };
	if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitorInfo))
	{
		LogWindowsError("GetMonitorInfoW", GetLastError());
		return false;
	}

	outWidth = monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left;
	outHeight = monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top;
	return true;
}

bool WindowsApplication::GetMonitorDisplayModes(std::vector<SIZE>& outModes) const
{
	outModes.clear();
	if (window == nullptr) { return false; }

	// 표시 모드는 모니터 장치 이름으로 조회하므로 MONITORINFOEXW로 이름까지 받는다.
	MONITORINFOEXW monitorInfo = {};
	monitorInfo.cbSize = sizeof(monitorInfo);
	if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitorInfo))
	{
		LogWindowsError("GetMonitorInfoW", GetLastError());
		return false;
	}

	DEVMODEW mode = {};
	mode.dmSize = sizeof(mode);
	for (DWORD modeIndex = 0; EnumDisplaySettingsW(monitorInfo.szDevice, modeIndex, &mode); ++modeIndex)
	{
		outModes.push_back({ static_cast<LONG>(mode.dmPelsWidth), static_cast<LONG>(mode.dmPelsHeight) });
	}
	return !outModes.empty();
}

bool WindowsApplication::SetClientSize(int width, int height)
{
	if (window == nullptr || windowMode != WindowMode::Windowed || IsIconic(window) || width <= 0 || height <= 0) { return false; }

	// 모니터보다 큰 창은 Windows가 줄여 요청과 다른 크기가 되므로 거절한다. 작업 영역보다 큰 것은 허용한다.
	int monitorWidth = 0, monitorHeight = 0;
	if (!GetMonitorSize(monitorWidth, monitorHeight) || width > monitorWidth || height > monitorHeight) { return false; }

	RECT workRect = {};
	SIZE frameSize = {};
	if (!GetWindowedFrameMetrics(workRect, frameSize)) { return false; }
	const LONG windowWidth = width + frameSize.cx;
	const LONG windowHeight = height + frameSize.cy;

	// 최대화된 창의 크기만 바꾸면 Windows가 최대화 상태로 계속 기억하므로 먼저 푼다.
	if (IsZoomed(window)) { ShowWindow(window, SW_RESTORE); }

	RECT currentRect = {};
	if (!GetWindowRect(window, &currentRect))
	{
		LogWindowsError("GetWindowRect", GetLastError());
		return false;
	}

	// 사용자가 놓은 왼쪽 위를 유지하되 오른쪽, 아래로 넘치면 안으로 옮긴다. 작업 영역보다 큰 창은 왼쪽 위에 붙여 제목 표시줄이 보이게 한다.
	// std::clamp는 아래 한계가 위 한계보다 크면 쓸 수 없어 나눠 계산한다. Windows.h의 min, max 매크로를 피하려고 괄호로 감싼다.
	const LONG left = (std::max)(workRect.left, (std::min)(currentRect.left, workRect.right - windowWidth));
	const LONG top = (std::max)(workRect.top, (std::min)(currentRect.top, workRect.bottom - windowHeight));
	if (!SetWindowPos(window, nullptr, left, top, windowWidth, windowHeight, SWP_NOZORDER | SWP_NOACTIVATE))
	{
		LogWindowsError("SetWindowPos", GetLastError());
		return false;
	}

	return true;
}

bool WindowsApplication::IsMinimized() const
{
	return window != nullptr && IsIconic(window) != FALSE;
}

float WindowsApplication::GetDpiScale() const
{
	if (window == nullptr) { return 1.0f; }

	// 0은 창 핸들이 잘못되었을 때만 온다.
	const UINT dpi = GetDpiForWindow(window);
	return dpi == 0 ? 1.0f : static_cast<float>(dpi) / USER_DEFAULT_SCREEN_DPI;
}

bool WindowsApplication::SetWindowMode(WindowMode mode)
{
	if (window == nullptr) { return false; }
	if (mode == windowMode) { return true; }
	// 화면 해상도를 바꾸는 처리가 아직 없다.
	if (mode == WindowMode::Fullscreen) { return false; }

	// 스타일만 바꾸면 테두리가 그대로 보인다. 크기와 위치를 바꾸지 않고 테두리를 다시 계산하게 한다.
	constexpr UINT refreshFrameFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED;

	if (mode == WindowMode::Windowed)
	{
		SetWindowLongPtrW(window, GWL_STYLE, windowedStyle);
		const bool placementRestored = SetWindowPlacement(window, &windowedPlacement) != FALSE;
		if (!placementRestored) { LogWindowsError("SetWindowPlacement", GetLastError()); }

		SetWindowPos(window, nullptr, 0, 0, 0, 0, refreshFrameFlags);
		windowMode = WindowMode::Windowed;
		return placementRestored;
	}

	MONITORINFO monitorInfo = { sizeof(monitorInfo) };
	if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitorInfo))
	{
		LogWindowsError("GetMonitorInfoW", GetLastError());
		return false;
	}

	WINDOWPLACEMENT placement = { sizeof(placement) };
	if (!GetWindowPlacement(window, &placement))
	{
		LogWindowsError("GetWindowPlacement", GetLastError());
		return false;
	}

	const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
	SetWindowLongPtrW(window, GWL_STYLE, (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);

	const RECT& monitorRect = monitorInfo.rcMonitor;
	const LONG monitorWidth = monitorRect.right - monitorRect.left;
	const LONG monitorHeight = monitorRect.bottom - monitorRect.top;
	if (!SetWindowPos(window, HWND_TOP, monitorRect.left, monitorRect.top, monitorWidth, monitorHeight, SWP_NOOWNERZORDER | SWP_FRAMECHANGED))
	{
		LogWindowsError("SetWindowPos", GetLastError());
		SetWindowLongPtrW(window, GWL_STYLE, style);
		SetWindowPos(window, nullptr, 0, 0, 0, 0, refreshFrameFlags);
		return false;
	}

	windowedStyle = style;
	windowedPlacement = placement;
	windowMode = WindowMode::WindowedFullscreen;
	return true;
}

WindowMode WindowsApplication::GetWindowMode() const
{
	return windowMode;
}

void WindowsApplication::SetMessageHook(WindowMessageHook hook)
{
	messageHook = hook;
}

bool WindowsApplication::SetFileDropEnabled(bool enabled)
{
	if (window == nullptr) { return false; }
	// 이미 원하는 상태면 다시 등록하거나 해제하지 않는다.
	if (enabled == (fileDropTarget != nullptr)) { return true; }

	if (!enabled)
	{
		ReleaseFileDropTarget();
		return true;
	}

	// Initialize에서 OLE를 준비하지 못했으면 등록할 수 없다. 실패 이유는 그때 로그로 남겼다.
	if (!oleInitialized) { return false; }

	WindowsFileDropTarget* target = new WindowsFileDropTarget(window, fileDragState, fileDropAccepted);
	const HRESULT registerResult = RegisterDragDrop(window, target);
	if (FAILED(registerResult))
	{
		// 등록되지 않았으므로 우리 참조만 놓으면 객체가 사라진다.
		target->Release();
		LogHResult("RegisterDragDrop", registerResult);
		return false;
	}

	fileDropTarget = target;
	return true;
}

const FileDragState& WindowsApplication::GetFileDragState() const
{
	return fileDragState;
}

void WindowsApplication::SetFileDropAccepted(bool accepted)
{
	fileDropAccepted = accepted;
}

void WindowsApplication::ReleaseFileDropTarget()
{
	if (fileDropTarget == nullptr) { return; }

	// 창이 살아 있는 동안 해제해야 한다. 해제하면 Windows가 자기 참조를 놓는다.
	const HRESULT revokeResult = RevokeDragDrop(window);
	if (FAILED(revokeResult)) { LogHResult("RevokeDragDrop", revokeResult); }

	fileDropTarget->Release();
	fileDropTarget = nullptr;
	// 끄는 도중에 꺼져도 다음에 읽는 쪽이 오래된 상태를 보지 않게 한다.
	fileDragState = {};
}

LRESULT WindowsApplication::WindowProc(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam)
{
	// 창 생성 중 객체 주소를 연결하기 전과 연결을 해제한 뒤의 메시지는 기록할 대상이 없다.
	WindowsApplication* windowsApplication = reinterpret_cast<WindowsApplication*>(GetWindowLongPtrW(windowHandle, GWLP_USERDATA));

	if (windowsApplication != nullptr && windowsApplication->messageHook != nullptr)
	{
		windowsApplication->messageHook(windowHandle, message, wParam, lParam);
	}

	if (windowsApplication != nullptr)
	{
		switch (message)
		{
		// WM_CLOSE는 앱이 거절할 수 있으므로 커서 설정을 바꾸지 않는다. 실제 종료 때는 Shutdown이 되돌린다.
		case WM_DESTROY:
			windowsApplication->SetCursorMode(CursorMode::Visible);
			break;

		case WM_KILLFOCUS:
			windowsApplication->UpdateCursorVisibility(true);
			// 요청한 상태는 유지하고 실제 붙잡기만 푼다.
			if (windowsApplication->cursorClipped)
			{
				if (ClipCursor(nullptr))
				{
					windowsApplication->cursorClipped = false;
				}
				else
				{
					LogWindowsError("ClipCursor", GetLastError());
				}
			}
			break;

		case WM_SETFOCUS:
		case WM_MOVE:
		case WM_SIZE:
			windowsApplication->UpdateCursorClip();
			windowsApplication->UpdateCursorVisibility();
			break;

		case WM_DPICHANGED:
			// 배율이 다른 모니터로 옮기거나 배율 설정을 바꾸면 온다. 창 모드는 Windows가 제안한 위치와 크기로 맞춰 보이는 크기를 유지한다.
			// 테두리 없는 전체 화면은 모니터의 실제 픽셀 크기가 그대로이므로 맞출 것이 없다.
			if (windowsApplication->windowMode == WindowMode::Windowed)
			{
				const RECT& suggestedRect = *reinterpret_cast<const RECT*>(lParam);
				if (!SetWindowPos(windowHandle, nullptr, suggestedRect.left, suggestedRect.top, suggestedRect.right - suggestedRect.left,
					suggestedRect.bottom - suggestedRect.top, SWP_NOZORDER | SWP_NOACTIVATE))
				{
					LogWindowsError("SetWindowPos", GetLastError());
				}
			}
			break;

		case WM_GETMINMAXINFO:
		{
			// Windows 기본 최대 크기는 테두리를 포함한 창 크기여서, 클라이언트 영역을 모니터만큼 키우면 줄어든다. 테두리만큼 넓힌다(Unreal과 같음).
			RECT workRect = {};
			SIZE frameSize = {};
			if (windowsApplication->GetWindowedFrameMetrics(workRect, frameSize))
			{
				MINMAXINFO* minMaxInfo = reinterpret_cast<MINMAXINFO*>(lParam);
				minMaxInfo->ptMaxTrackSize.x += frameSize.cx;
				minMaxInfo->ptMaxTrackSize.y += frameSize.cy;
			}
			return 0;
		}

		case WM_SETCURSOR:
			if (reinterpret_cast<HWND>(wParam) == windowHandle && LOWORD(lParam) == HTCLIENT)
			{
				windowsApplication->UpdateCursorVisibility();
				return TRUE;
			}
			break;

		case WM_MOUSEMOVE:
		case WM_CAPTURECHANGED:
			windowsApplication->UpdateCursorVisibility();
			break;

		default:
			break;
		}

		// 기록 후에도 아래 DefWindowProcW로 넘겨 Alt+F4 같은 시스템 키 처리를 유지한다.
		RecordInputMessage(windowHandle, windowsApplication->inputState, windowsApplication->lastAbsoluteMousePosition, message, wParam, lParam);
	}

	if (message == WM_CLOSE && windowsApplication != nullptr)
	{
		// 앱이 닫기를 거절할 수 있으므로 요청만 기록한다. 창은 프레임 루프를 마친 뒤 Shutdown이 파괴한다.
		windowsApplication->closeRequestPending = true;
		return 0;
	}

	if (message == WM_DESTROY)
	{
		if (windowsApplication == nullptr || !windowsApplication->shutdownStarted)
		{
			PostQuitMessage(0);
		}

		return 0;
	}

	if (message == WM_NCDESTROY)
	{
		WindowsApplication* application = reinterpret_cast<WindowsApplication*>(GetWindowLongPtrW(windowHandle, GWLP_USERDATA));
		if (application != nullptr)
		{
			application->window = nullptr;

			SetWindowLongPtrW(windowHandle, GWLP_USERDATA, 0);
		}
	}

	return DefWindowProcW(windowHandle, message, wParam, lParam);
}

const InputState& WindowsApplication::GetInputState() const
{
	return inputState;
}

void WindowsApplication::SetCursorMode(CursorMode mode)
{
	if (mode == cursorMode) { return; }

	if (mode == CursorMode::Captured && !GetCursorPos(&capturedCursorPosition))
	{
		// 붙잡을 위치를 모르면 상태를 바꾸지 않는다.
		LogWindowsError("GetCursorPos", GetLastError());
		return;
	}

	cursorMode = mode;
	UpdateCursorClip();
	UpdateCursorVisibility();
}

void WindowsApplication::SetCursorShape(CursorShape shape)
{
	// 매 프레임 같은 모양으로 불려도 SetCursor를 반복하지 않는다.
	if (cursorShape == shape) { return; }

	cursorShape = shape;
	UpdateCursorVisibility();
}

bool WindowsApplication::RegisterRawMouseInput()
{
	RAWINPUTDEVICE device{};
	device.usUsagePage = 0x01; // Generic Desktop Controls
	device.usUsage = 0x02;     // Mouse
	device.dwFlags = 0;
	device.hwndTarget = window;

	if (!RegisterRawInputDevices(&device, 1, static_cast<UINT>(sizeof(device))))
	{
		LogWindowsError("RegisterRawInputDevices", GetLastError());
		return false;
	}

	rawMouseInputRegistered = true;
	return true;
}

bool WindowsApplication::UnregisterRawMouseInput()
{
	if (!rawMouseInputRegistered) { return true; }

	RAWINPUTDEVICE device{};
	device.usUsagePage = 0x01; // Generic Desktop Controls
	device.usUsage = 0x02;     // Mouse
	device.dwFlags = RIDEV_REMOVE;
	device.hwndTarget = nullptr;

	if (!RegisterRawInputDevices(&device, 1, static_cast<UINT>(sizeof(device))))
	{
		LogWindowsError("RegisterRawInputDevices", GetLastError());
		return false;
	}

	rawMouseInputRegistered = false;
	return true;
}

bool WindowsApplication::UpdateCursorClip()
{
	const bool shouldClip = cursorMode == CursorMode::Captured && window != nullptr && GetFocus() == window && !IsIconic(window);

	if (shouldClip)
	{
		return ApplyCursorClip();
	}

	if (!cursorClipped) { return true; }

	if (!ClipCursor(nullptr))
	{
		LogWindowsError("ClipCursor", GetLastError());
		return false;
	}

	cursorClipped = false;
	return true;
}

bool WindowsApplication::ApplyCursorClip()
{
	// right와 bottom은 포함하지 않으므로 커서가 머물 수 있는 곳은 붙잡은 한 점뿐이다. 다른 곳에 있던 커서는 이 점으로 옮겨진다.
	const RECT clipRect{ capturedCursorPosition.x, capturedCursorPosition.y, capturedCursorPosition.x + 1, capturedCursorPosition.y + 1 };

	if (!ClipCursor(&clipRect))
	{
		LogWindowsError("ClipCursor", GetLastError());
		return false;
	}

	cursorClipped = true;
	return true;
}

void WindowsApplication::UpdateCursorVisibility(bool forceVisible)
{
	if (window == nullptr) { return; }

	// 다른 창이나 비클라이언트 영역의 커서를 덮어쓰지 않는다. 캡처 중에는 창 밖도 제어할 수 있다.
	if (GetCapture() != window)
	{
		POINT cursorPosition{};
		if (!GetCursorPos(&cursorPosition))
		{
			LogWindowsError("GetCursorPos", GetLastError());
			return;
		}

		if (WindowFromPoint(cursorPosition) != window) { return; }

		RECT clientRect{};
		if (!GetClientRect(window, &clientRect))
		{
			LogWindowsError("GetClientRect", GetLastError());
			return;
		}

		if (!ScreenToClient(window, &cursorPosition))
		{
			LogWindowsError("ScreenToClient", GetLastError());
			return;
		}

		if (!PtInRect(&clientRect, cursorPosition)) { return; }
	}

	const bool shouldShow = forceVisible || cursorMode == CursorMode::Visible || GetFocus() != window || IsIconic(window);
	HCURSOR cursor = nullptr;
	if (shouldShow)
	{
		cursor = LoadCursorW(nullptr, ToSystemCursorName(cursorShape));
		if (cursor == nullptr)
		{
			LogWindowsError("LoadCursorW", GetLastError());
			return;
		}
	}

	// 반환값은 이전 커서 핸들이므로 nullptr을 실패로 해석하지 않는다.
	SetCursor(cursor);
}
