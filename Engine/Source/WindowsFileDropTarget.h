#pragma once

#include "Input/FileDragState.h"

#include <Windows.h>
#include <ole2.h>

/**
 * 창에 놓이는 파일을 받아 FileDragState에 기록하는 OLE 드롭 대상이다.
 * RegisterDragDrop으로 창에 등록해 쓰며, 등록을 해제할 때까지 state와 dropAccepted가 살아 있어야 한다.
 * new로 만들고 Release로 놓는다. 메인 스레드에서만 사용한다.
 */
class WindowsFileDropTarget final : public IDropTarget
{
public:
	WindowsFileDropTarget(HWND inWindow, FileDragState& inState, const bool& inDropAccepted);

	WindowsFileDropTarget(const WindowsFileDropTarget&) = delete;
	WindowsFileDropTarget& operator=(const WindowsFileDropTarget&) = delete;

	// IUnknown
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID interfaceID, void** outObject) override;
	ULONG STDMETHODCALLTYPE AddRef() override;
	ULONG STDMETHODCALLTYPE Release() override;

	// IDropTarget
public:
	HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* dataObject, DWORD keyState, POINTL cursorPosition, DWORD* effect) override;
	HRESULT STDMETHODCALLTYPE DragOver(DWORD keyState, POINTL cursorPosition, DWORD* effect) override;
	HRESULT STDMETHODCALLTYPE DragLeave() override;
	HRESULT STDMETHODCALLTYPE Drop(IDataObject* dataObject, DWORD keyState, POINTL cursorPosition, DWORD* effect) override;

private:
	// 참조 수가 0이 되면 Release가 delete한다. 다른 경로로는 소멸시키지 않는다.
	~WindowsFileDropTarget() = default;

	/** 지금 놓으면 복사로 받을 수 있는지 반환한다. allowedEffects는 끌어온 쪽이 허용한 효과다. */
	bool CanAcceptCopy(DWORD allowedEffects) const;

	/** 화면 좌표를 클라이언트 좌표로 바꿔 기록한다. 변환에 실패하면 이전 위치를 유지한다. */
	void UpdatePosition(POINTL cursorPosition);

private:
	HWND window;
	FileDragState& state;
	// 앱이 정한 값이다. true면 복사 커서를 보이고 Drop을 받는다.
	const bool& dropAccepted;
	// 생성한 쪽이 참조 하나를 갖고 시작한다.
	ULONG referenceCount = 1;
};
