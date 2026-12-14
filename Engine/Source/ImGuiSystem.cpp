#include "ImGuiSystem.h"

#include "Core/Log.h"
#include "Font.h"
#include "Input/InputState.h"
#include "Input/Key.h"

#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <imgui.h>
#include <imgui_impl_win32.h>

// imgui_impl_win32.h는 Windows.h에 의존하지 않으려고 이 선언을 막아 두므로, 사용하는 쪽에서 직접 선언한다.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
	/** ImGui 커서 종류를 엔진 커서 모양으로 바꾼다. 숨김과 알 수 없는 값은 Arrow다. */
	CursorShape ToCursorShape(ImGuiMouseCursor cursor)
	{
		switch (cursor)
		{
		case ImGuiMouseCursor_TextInput:  return CursorShape::TextInput;
		case ImGuiMouseCursor_ResizeAll:  return CursorShape::ResizeAll;
		case ImGuiMouseCursor_ResizeNS:   return CursorShape::ResizeNS;
		case ImGuiMouseCursor_ResizeEW:   return CursorShape::ResizeEW;
		case ImGuiMouseCursor_ResizeNESW: return CursorShape::ResizeNESW;
		case ImGuiMouseCursor_ResizeNWSE: return CursorShape::ResizeNWSE;
		case ImGuiMouseCursor_Hand:       return CursorShape::Hand;
		case ImGuiMouseCursor_Wait:       return CursorShape::Wait;
		case ImGuiMouseCursor_Progress:   return CursorShape::Progress;
		case ImGuiMouseCursor_NotAllowed: return CursorShape::NotAllowed;
		case ImGuiMouseCursor_Arrow:
		default:                          return CursorShape::Arrow;
		}
	}
}

ImGuiSystem::~ImGuiSystem()
{
	Shutdown();
}

bool ImGuiSystem::Initialize(HWND window, std::shared_ptr<const Font> font)
{
	if (context != nullptr) { return false; }

	// 헤더와 링크한 라이브러리의 버전 및 구조체 크기가 다르면 여기서 멈춘다.
	IMGUI_CHECKVERSION();
	context = ImGui::CreateContext();
	// 다른 Context가 이미 현재로 지정되어 있으면 CreateContext가 그쪽으로 되돌리므로 직접 지정한다.
	ImGui::SetCurrentContext(context);

	// 실행 위치에 imgui.ini를 만들지 않는다. 레이아웃 저장 위치는 도킹 단계에서 정한다.
	ImGui::GetIO().IniFilename = nullptr;

	// 커서 모양과 표시는 엔진의 WindowsApplication이 정한다. ImGui가 원하는 모양은
	// GetRequestedCursorShape로 읽어 엔진에 넘기므로 백엔드가 커서를 직접 바꾸지 않게 한다.
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

	RegisterDefaultFont(std::move(font));

	if (!ImGui_ImplWin32_Init(window))
	{
		Log::Write(LogLevel::Error, "ImGui", "Win32 platform backend initialization failed");
		Shutdown();
		return false;
	}
	isPlatformBackendInitialized = true;

	return true;
}

void ImGuiSystem::Shutdown()
{
	if (context == nullptr) { return; }

	// 백엔드 정리와 파괴는 현재 Context를 대상으로 하므로 소유한 Context를 지정한다.
	ImGui::SetCurrentContext(context);

	if (isPlatformBackendInitialized)
	{
		ImGui_ImplWin32_Shutdown();
		isPlatformBackendInitialized = false;
	}

	ImGui::DestroyContext(context);
	context = nullptr;
	defaultFont.reset();
}

void ImGuiSystem::RegisterDefaultFont(std::shared_ptr<const Font> font)
{
	if (font == nullptr)
	{
		Log::Write(LogLevel::Warning, "ImGui", "Default font is missing; using the built-in font");
		return;
	}

	const std::span<const std::byte> bytes = font->GetBytes();
	if (bytes.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
	{
		Log::Write(LogLevel::Warning, "ImGui", "Default font exceeds the size supported by ImGui");
		return;
	}

	ImGuiIO& io = ImGui::GetIO();
	ImFontConfig config;
	config.FontDataOwnedByAtlas = false;
	config.Flags |= ImFontFlags_NoLoadError;
	ImFont* imguiFont = io.Fonts->AddFontFromMemoryTTF(const_cast<std::byte*>(bytes.data()), static_cast<int>(bytes.size()), 0.0f, &config);
	if (imguiFont == nullptr)
	{
		Log::Write(LogLevel::Warning, "ImGui", "Failed to register the default font");
		return;
	}

	io.FontDefault = imguiFont;
	defaultFont = std::move(font);
}

void ImGuiSystem::BeginFrame()
{
	// Win32 백엔드가 창 크기, 경과 시간과 마우스 상태를 먼저 채워야 NewFrame이 그 값을 사용한다.
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
}

CursorShape ImGuiSystem::GetRequestedCursorShape() const
{
	if (context == nullptr || ImGui::GetCurrentContext() != context) { return CursorShape::Arrow; }

	return ToCursorShape(ImGui::GetMouseCursor());
}

void ImGuiSystem::RenderFrame()
{
	// 렌더러가 Sketch에서 ImGui::GetDrawData로 이 결과를 읽는다.
	ImGui::Render();
}

void ImGuiSystem::HandleWindowMessage(HWND windowHandle, UINT message, WPARAM wParam, LPARAM lParam)
{
	// 백엔드가 커서를 바꾸지 않도록 NoMouseCursorChange를 켜 두었으므로 반환값은 필요 없다.
	ImGui_ImplWin32_WndProcHandler(windowHandle, message, wParam, lParam);
}

void ImGuiSystem::SetMousePosition(int x, int y)
{
	ImGui::GetIO().AddMousePosEvent(static_cast<float>(x), static_cast<float>(y));
}

void ImGuiSystem::ConsumeCapturedInput(InputState& input) const
{
	if (context == nullptr || ImGui::GetCurrentContext() != context) { return; }

	const ImGuiIO& io = ImGui::GetIO();
	// 마우스가 ImGui 창 위에 있거나 ImGui가 끌기 중이면 그 클릭은 ImGui의 것이다.
	if (io.WantCaptureMouse)
	{
		for (const Key button : { Key::MouseLeft, Key::MouseRight, Key::MouseMiddle }) { input.ConsumeKey(button); }
	}
	// 포커스만으로 참이 되는 WantCaptureKeyboard가 아니라 글자 입력 중일 때만 뺀다. 그래야 창을 닫는 게임 키(Tab 등)가 막히지 않는다.
	if (io.WantTextInput)
	{
		for (std::size_t index = 0; index < KeyCount; ++index)
		{
			const Key key = static_cast<Key>(index);
			if (key != Key::MouseLeft && key != Key::MouseRight && key != Key::MouseMiddle) { input.ConsumeKey(key); }
		}
	}
}

void ImGuiSystem::SetDpiScale(float scale)
{
	if (context == nullptr || scale == appliedDpiScale) { return; }

	// ScaleAllSizes는 반올림하므로 지금 스타일에 거듭 곱하지 않고 기본 스타일에서 다시 만든다.
	ImGuiStyle style;
	style.ScaleAllSizes(scale);
	style.FontScaleDpi = scale;
	ImGui::GetStyle() = style;
	appliedDpiScale = scale;
}

bool ImGuiSystem::IsRendererBackendReady() const
{
	if (context == nullptr || ImGui::GetCurrentContext() != context) { return false; }

	// TODO: 렌더러가 ImGui 준비 결과를 공개하면 그 결과로 바꾼다.
	// 지금은 렌더러의 ImGuiModule::Init이 모두 성공했을 때만 설정하는 값을 확인한다.
	const ImGuiIO& io = ImGui::GetIO();
	return io.BackendRendererName != nullptr && (io.BackendFlags & ImGuiBackendFlags_RendererHasTextures) != 0;
}
