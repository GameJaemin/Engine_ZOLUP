#pragma once

#include "ObjectID.h"
#include "Scene/SceneSnapshot.h"
#include "Texture/BakedEnvironmentFile.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

class Component;
class EditorSelection;
class GameObject;
class World;
class Component;
template <typename Base> struct TypeInfo;

class InspectorPanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * 선택 객체가 없거나 삭제 예정이면 창 내부를 비워둔다.
	 * 호출 중 선택 객체를 실제 파괴하거나 컴포넌트 목록의 구조를 변경하지 않는다.
	 * Add Component 메뉴나 컴포넌트 머리글의 Remove Component에서 고른 변경은 요청으로만 남기며, 실제 변경은 ApplyPendingComponentChange가 한다.
	 */
	void Draw(EditorSelection& selection);

	/** 바로 앞 Draw에서 선택 객체의 이름이나 속성 값을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

	/**
	 * Draw가 남긴 컴포넌트 추가 또는 제거 요청을 world에서 처리하고 비운다. 패널 순회가 끝난 뒤 호출한다.
	 * 대상 객체가 world에 없거나 삭제 예정이면 아무 일도 하지 않는다. 추가나 제거를 적용했으면 true를 반환한다.
	 */
	bool ApplyPendingComponentChange(World& world);

	/** 컴포넌트 복사본을 비운다. 복사본이 쥔 에셋 객체를 더 쓰지 않게 될 때(리임포트) 부른다. */
	void ClearCopiedComponent() { copiedComponent.reset(); }

	/** 프리팹 줄의 적용 버튼이 남긴 인스턴스 루트 ID를 꺼내고 비운다. 처리는 Hierarchy의 적용 요청과 같은 곳에서 한다. */
	std::optional<ObjectID> TakeApplyPrefabRequest() { return std::exchange(applyPrefabRequest, std::nullopt); }

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Inspector";

private:
	/** 컴포넌트 목록 아래에 Add Component 버튼과 타입 메뉴를 그린다. 고른 타입은 요청으로만 남긴다. */
	void DrawAddComponentMenu(const GameObject& selected);

	/** selected가 프리팹 인스턴스 루트이면 원본 파일 이름과 적용 버튼을 그린다. 적용은 요청으로만 남긴다. */
	void DrawPrefabRow(const GameObject& selected);

	/**
	 * 바로 앞에 그린 컴포넌트 머리글의 우클릭 메뉴를 그린다. 값 붙여넣기는 component에 바로 쓰고, 새 컴포넌트로 붙여넣기와 Remove Component는 요청으로만 남긴다.
	 * typeInfo가 nullptr(등록되지 않은 타입)이거나 내부용 타입이면 복사, 값 붙여넣기 및 제거를 잠그고, Transform은 제거만 잠근다.
	 */
	void DrawComponentContextMenu(const GameObject& selected, const TypeInfo<Component>* typeInfo, Component& component);

	/** component가 SkyLightComponent(Cubemap 모드) 또는 ReflectionCaptureComponent이고 원본 큐브가 있으면 구운 환경 파일의 상태와 Bake 버튼을 그린다. */
	void DrawEnvironmentBake(const Component& component);

private:
	enum class ComponentChangeKind : unsigned char { Add, Remove };

	/** Draw가 남긴 컴포넌트 변경 요청이다. 객체는 주소 대신 ID로 담아, 처리 시점에 객체가 사라졌으면 world에서 찾지 못하게 한다. */
	struct PendingComponentChange
	{
		ComponentChangeKind kind;
		ObjectID target;
		// 추가할 타입이거나 뗄 컴포넌트의 실제 타입이다. 등록부가 소유하며 nullptr가 아니다.
		const TypeInfo<Component>* type;
		// Add일 때 새 컴포넌트에 쓸 값이다. 비어 있으면 기본값으로 붙인다.
		std::optional<ComponentSnapshot> values;
	};

	/** 마지막으로 확인한 구운 환경 파일 상태다. 원본 경로나 원본, 구운 파일의 수정 시각이 달라지면 다시 확인한다. */
	struct BakedEnvironmentCheck
	{
		// 확인한 원본 큐브의 저장소 기준 경로다. 비어 있으면 아직 확인하지 않았다.
		std::string sourceAssetPath;
		// 확인할 때 원본 파일의 수정 시각이다. 파일을 찾지 못하면 기본값이다.
		std::filesystem::file_time_type sourceWriteTime{};
		// 확인할 때 구운 파일의 수정 시각이다. nullopt면 구운 파일이 없었다.
		std::optional<std::filesystem::file_time_type> bakedWriteTime;
		// nullopt면 원본을 읽지 못했다.
		std::optional<BakedEnvironmentFileStatus> status;
	};

	// 한 프레임에 하나만 받는다. 마우스로 메뉴 항목 두 개를 같은 프레임에 고를 수 없기 때문이다.
	std::optional<PendingComponentChange> pendingComponentChange;
	// 우클릭 메뉴의 "컴포넌트 복사"가 담은 값이다. 비어 있으면 아직 복사하지 않았다. 에디터를 끄면 사라진다.
	std::optional<ComponentSnapshot> copiedComponent;
	// 프리팹 줄의 적용 버튼이 남긴 인스턴스 루트다. World를 통째로 바꾸므로 EditorApplication이 다음 갱신에서 꺼내 처리한다.
	std::optional<ObjectID> applyPrefabRequest;
	// Add Component 목록의 검색어다. 목록을 열 때마다 비운다.
	std::string addComponentFilter;
	BakedEnvironmentCheck bakedEnvironmentCheck;
	// Draw 시작에서 비우고 편집이 적용되면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
};
