#pragma once

#include <windows.h>


inline const wchar_t g_wndTitle[] = L"Hakko Fur Viewer";
inline const wchar_t g_wndClass[] = L"HakkoFur";

inline HWND g_hWnd = nullptr;

inline int g_width;
inline int g_height;


namespace Hakko
{
	class GameService;
	class RenderAdapter;
	// class PhysicsAdapter;
}


class WinAdapter
{
public:
	WinAdapter() : serviceCore(nullptr), renderCore(nullptr) {}
	~WinAdapter() = default;

public:
	bool Init(HWND hWnd, int width, int height);
	void Exit();
	
	void OnResize(int width, int height);

	void OnWndInput(MSG msg);


	void FrameUpdate();

private:
	Hakko::GameService* serviceCore;
	Hakko::RenderAdapter* renderCore;
	// PhysicsAdapter* physicsCore;
	
	void Update();

	void Render();

};
