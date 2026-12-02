#include "WindowsFileDropTarget.h"

#include <shellapi.h>

#include <string>
#include <utility>

namespace
{
	/** 드래그 데이터에서 파일과 폴더의 절대 경로를 읽는다. 파일 목록이 아닌 데이터면 빈 목록이다. */
	std::vector<std::filesystem::path> ReadFilePaths(IDataObject* dataObject)
	{
		std::vector<std::filesystem::path> paths;
		if (dataObject == nullptr) { return paths; }

		// 같은 드래그가 여러 형식을 담을 수 있으므로 파일 목록(CF_HDROP) 형식을 요청한다.
		FORMATETC format = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
		STGMEDIUM medium = {};
		if (FAILED(dataObject->GetData(&format, &medium))) { return paths; }

		// CF_HDROP으로 받은 hGlobal이 곧 HDROP이다. 잠그는 일은 DragQueryFileW가 안에서 한다.
		const HDROP drop = static_cast<HDROP>(medium.hGlobal);
		if (drop != nullptr)
		{
			// 인덱스에 0xFFFFFFFF를 주면 항목 수를 반환한다.
			const UINT fileCount = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
			for (UINT index = 0; index < fileCount; ++index)
			{
				// 버퍼 없이 부르면 널 문자를 뺀 길이를 반환한다.
				const UINT length = DragQueryFileW(drop, index, nullptr, 0);
				if (length == 0) { continue; }

				std::wstring path(length, L'\0');
				DragQueryFileW(drop, index, path.data(), length + 1);
				paths.emplace_back(std::move(path));
			}
		}

		// GetData로 받은 메모리는 받은 쪽이 해제한다.
		ReleaseStgMedium(&medium);
		return paths;
	}
}

WindowsFileDropTarget::WindowsFileDropTarget(HWND inWindow, FileDragState& inState, const bool& inDropAccepted)
	: window(inWindow)
	, state(inState)
	, dropAccepted(inDropAccepted)
{
}

HRESULT WindowsFileDropTarget::QueryInterface(REFIID interfaceID, void** outObject)
{
	if (outObject == nullptr) { return E_POINTER; }

	if (interfaceID == IID_IUnknown || interfaceID == IID_IDropTarget)
	{
		*outObject = static_cast<IDropTarget*>(this);
		AddRef();
		return S_OK;
	}

	*outObject = nullptr;
	return E_NOINTERFACE;
}

ULONG WindowsFileDropTarget::AddRef()
{
	// 메인 스레드에서만 호출되므로 원자적 연산을 쓰지 않는다.
	return ++referenceCount;
}

ULONG WindowsFileDropTarget::Release()
{
	const ULONG remaining = --referenceCount;
	if (remaining == 0) { delete this; }

	return remaining;
}

HRESULT WindowsFileDropTarget::DragEnter(IDataObject* dataObject, DWORD, POINTL cursorPosition, DWORD* effect)
{
	// 파일이 아닌 드래그(텍스트 등)는 paths가 비어 받지 않는다.
	state.paths = ReadFilePaths(dataObject);
	state.isDragging = !state.paths.empty();
	state.wasDropped = false;
	UpdatePosition(cursorPosition);

	*effect = CanAcceptCopy(*effect) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
	return S_OK;
}

HRESULT WindowsFileDropTarget::DragOver(DWORD, POINTL cursorPosition, DWORD* effect)
{
	UpdatePosition(cursorPosition);

	*effect = CanAcceptCopy(*effect) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
	return S_OK;
}

HRESULT WindowsFileDropTarget::DragLeave()
{
	state.isDragging = false;
	state.paths.clear();
	return S_OK;
}

HRESULT WindowsFileDropTarget::Drop(IDataObject*, DWORD, POINTL cursorPosition, DWORD* effect)
{
	// 경로는 DragEnter에서 읽어 둔 것을 쓴다.
	const bool accepted = CanAcceptCopy(*effect);
	UpdatePosition(cursorPosition);
	state.isDragging = false;
	state.wasDropped = accepted;
	// 받지 않으면 다음 프레임까지 기다리지 않고 바로 비운다.
	if (!accepted) { state.paths.clear(); }

	*effect = accepted ? DROPEFFECT_COPY : DROPEFFECT_NONE;
	return S_OK;
}

bool WindowsFileDropTarget::CanAcceptCopy(DWORD allowedEffects) const
{
	return state.isDragging && dropAccepted && (allowedEffects & DROPEFFECT_COPY) != 0;
}

void WindowsFileDropTarget::UpdatePosition(POINTL cursorPosition)
{
	POINT point = { cursorPosition.x, cursorPosition.y };
	if (!ScreenToClient(window, &point)) { return; }

	state.position.x = point.x;
	state.position.y = point.y;
}
