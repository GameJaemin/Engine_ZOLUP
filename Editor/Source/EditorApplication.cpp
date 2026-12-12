#include "EditorApplication.h"

#include "AssetManager.h"
#include "Camera/CameraViewInfo.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "EditorComponentVisualizers.h"
#include "Engine.h"
#include "Font.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Renderer/RenderScene.h"
#include "SelectionBounds.h"
#include "SelectionHighlight.h"
#include "WidgetPreviewViewport.h"
#include "World.h"
#include "WorldContext.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	// 기본 도킹 배치와 창 생성에서 같은 이름을 사용한다.
	constexpr const char* PlayToolbarWindowName = "Play Toolbar";

	std::string ResolveLayoutIniPath()
	{
		std::filesystem::path iniPath;
		if (!Paths::GetAbsolutePath("Saved/Editor/imgui.ini", iniPath))
		{
			Log::Write(LogLevel::Warning, "Editor", "Could not resolve the editor layout path");
			return {};
		}

		std::error_code error;
		std::filesystem::create_directories(iniPath.parent_path(), error);
		if (error)
		{
			Log::Write(LogLevel::Warning, "Editor", "Could not create the editor layout directory: " + error.message());
			return {};
		}

		const std::u8string utf8Path = iniPath.u8string();
		return std::string(utf8Path.begin(), utf8Path.end());
	}

	void LoadEditorFont()
	{
		const std::shared_ptr<const Font> editorFont = AssetManager::Get().LoadFont("Editor/Content/Fonts/NotoSansCJKkr-Regular.otf");
		if (editorFont == nullptr) { return; }

		const std::span<const std::byte> bytes = editorFont->GetBytes();
		if (bytes.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
		{
			Log::Write(LogLevel::Warning, "Editor", "Editor font exceeds the size supported by ImGui");
			return;
		}

		ImGuiIO& io = ImGui::GetIO();
		ImFontConfig config;
		// AssetManager의 캐시가 ImGui Context가 파괴될 때까지 원본 바이트를 보관한다.
		config.FontDataOwnedByAtlas = false;
		config.Flags |= ImFontFlags_NoLoadError;

		ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<std::byte*>(bytes.data()), static_cast<int>(bytes.size()), 0.0f, &config);
		if (font == nullptr)
		{
			Log::Write(LogLevel::Warning, "Editor", "Failed to register the editor font");
			return;
		}

		io.FontDefault = font;

		// 아이콘 글자를 기본 폰트에 합쳐 Hierarchy 라벨 문자열 안에서 바로 쓸 수 있게 한다. 실패해도 글자만 빈 칸으로 보인다.
		const std::shared_ptr<const Font> iconFont = AssetManager::Get().LoadFont("Editor/Content/Fonts/FontAwesome/Font Awesome 7 Free-Solid-900.otf");
		if (iconFont == nullptr) { return; }

		const std::span<const std::byte> iconBytes = iconFont->GetBytes();
		ImFontConfig iconConfig;
		iconConfig.MergeMode = true;
		iconConfig.FontDataOwnedByAtlas = false;
		iconConfig.Flags |= ImFontFlags_NoLoadError;
		if (io.Fonts->AddFontFromMemoryTTF(const_cast<std::byte*>(iconBytes.data()), static_cast<int>(iconBytes.size()), 0.0f, &iconConfig) == nullptr)
		{
			Log::Write(LogLevel::Warning, "Editor", "Failed to merge the editor icon font");
		}
	}

	// 메뉴 막대와 저장 확인 창에 보일 맵 이름이다. 파일 없이 시작한 맵은 Untitled다.
	std::string MakeLevelDisplayName(const std::filesystem::path& levelPath)
	{
		if (levelPath.empty()) { return "Untitled"; }

		// ImGui는 UTF-8 글자를 받으므로 u8string의 바이트를 그대로 옮긴다.
		const std::u8string fileName = levelPath.filename().u8string();
		return std::string(fileName.begin(), fileName.end());
	}

	// label 버튼을 color 계열로 그리고, 눌렸으면 true를 반환한다(ImGui::Button과 같음). 마우스를 올리면 밝게, 누르는 동안 어둡게 한다.
	bool ColoredButton(const char* label, const ImVec4& color)
	{
		ImGui::PushStyleColor(ImGuiCol_Button, color);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x * 1.2f, color.y * 1.2f, color.z * 1.2f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(color.x * 0.8f, color.y * 0.8f, color.z * 0.8f, 1.0f));
		const bool clicked = ImGui::Button(label);
		ImGui::PopStyleColor(3);
		return clicked;
	}

	struct PickSegment
	{
		Vector3 start;
		Vector3 end;
	};

	std::optional<PickSegment> BuildPickSegment(const ViewportPickClick& click, const CameraViewInfo& camera)
	{
		Matrix4x4 projection;
		if (!camera.CalculateProjectionMatrix(click.aspectRatio, projection)) { return std::nullopt; }

		const float screenX = click.imageUV.x * 2.0f - 1.0f;
		const float screenY = 1.0f - click.imageUV.y * 2.0f;
		const float viewX = screenX / projection.m[0][0];
		const float viewY = screenY / projection.m[1][1];
		const bool isPerspective = camera.projectionMode == CameraProjectionMode::Perspective;
		const float nearScale = isPerspective ? camera.nearClipDistance : 1.0f;
		const float farScale = isPerspective ? camera.farClipDistance : 1.0f;

		// 원근 투영의 화면 좌표는 깊이로 나눈 값이다. near와 far의 깊이를 각각 곱해 되돌린다.
		const Vector3 viewStart{ viewX * nearScale, viewY * nearScale, camera.nearClipDistance };
		const Vector3 viewEnd{ viewX * farScale, viewY * farScale, camera.farClipDistance };
		const Matrix4x4 cameraToWorld = Matrix4x4::CreateFromQuaternion(camera.rotation) * Matrix4x4::CreateTranslation(camera.position);
		const Vector3 start = cameraToWorld.TransformPoint(viewStart);
		const Vector3 end = cameraToWorld.TransformPoint(viewEnd);
		const Vector3 direction = end - start;
		const float lengthSquared = direction.Dot(direction);
		if (!std::isfinite(lengthSquared) || lengthSquared <= 0.0f) { return std::nullopt; }
		return PickSegment{ start, end };
	}

	bool IntersectPickTriangle(const Vector3& start, const Vector3& direction, const Vector3& a, const Vector3& b, const Vector3& c, float& outFraction)
	{
		const Vector3 edgeAB = b - a;
		const Vector3 edgeAC = c - a;
		const Vector3 perpendicular = direction.Cross(edgeAC);
		const float determinant = edgeAB.Dot(perpendicular);
		// 시계 방향 앞면만 그리는 일반 메시와 같은 기준이다. 평행하거나 면적이 0인 면도 여기서 제외된다.
		if (!(determinant > 0.0f) || !std::isfinite(determinant)) { return false; }

		// u와 v는 교점의 삼각형 내부 좌표다. 나누기 전에 determinant 배율로 비교한다.
		const Vector3 fromA = start - a;
		const float u = fromA.Dot(perpendicular);
		if (!(u >= 0.0f && u <= determinant)) { return false; }
		const Vector3 cross = fromA.Cross(edgeAB);
		const float v = direction.Dot(cross);
		if (!(v >= 0.0f && v <= determinant - u)) { return false; }

		// direction은 end - start다. 이 비율이 0이면 near, 1이면 far에 닿는다.
		const float fraction = edgeAC.Dot(cross) / determinant;
		if (!(fraction >= 0.0f && fraction <= 1.0f)) { return false; }
		outFraction = fraction;
		return true;
	}

	/** 선분이 가장 먼저 닿는 메시의 객체를 돌려준다. 에디터에서 숨긴 객체는 고르지 않는다. 없으면 nullptr이다. */
	GameObject* PickGameObject(World& world, const EditorVisibility& visibility, const PickSegment& segment)
	{
		const Vector3 direction = segment.end - segment.start;
		GameObject* closestObject = nullptr;
		float closestFraction = 1.0f;

		for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
		{
			if (object->IsPendingDestroy()) { continue; }
			// 숨긴 객체와 꺼진 객체는 그려지지 않으므로 고르지 않는다.
			if (visibility.IsHidden(*object) || !object->IsActiveInHierarchy()) { continue; }
			const TransformComponent* transform = object->GetComponent<TransformComponent>();
			if (transform == nullptr) { continue; }
			const Matrix4x4 worldMatrix = transform->GetWorldMatrix();

			for (const std::unique_ptr<Component>& component : object->GetComponents())
			{
				const StaticMeshComponent* meshComponent = dynamic_cast<const StaticMeshComponent*>(component.get());
				if (meshComponent == nullptr) { continue; }
				const std::shared_ptr<const StaticMesh>& mesh = meshComponent->GetStaticMesh();
				if (!IsAssetUsable(mesh) || !mesh->skinWeights.empty()) { continue; }

				for (std::size_t index = 2; index < mesh->indices.size(); index += 3)
				{
					const std::uint32_t aIndex = mesh->indices[index - 2];
					const std::uint32_t bIndex = mesh->indices[index - 1];
					const std::uint32_t cIndex = mesh->indices[index];
					const std::size_t vertexCount = mesh->vertices.size();
					if (aIndex >= vertexCount || bIndex >= vertexCount || cIndex >= vertexCount) { continue; }

					const Vector3 a = worldMatrix.TransformPoint(mesh->vertices[aIndex].position);
					const Vector3 b = worldMatrix.TransformPoint(mesh->vertices[bIndex].position);
					const Vector3 c = worldMatrix.TransformPoint(mesh->vertices[cIndex].position);
					float fraction = 0.0f;
					if (!IntersectPickTriangle(segment.start, direction, a, b, c, fraction)) { continue; }
					if (closestObject != nullptr && fraction >= closestFraction) { continue; }
					closestFraction = fraction;
					closestObject = object.get();
				}
			}
		}

		return closestObject;
	}

	/** 클릭으로 찾은 객체를 선택한다. Ctrl 클릭이면 선택에 추가하거나 빼고, 아니면 그 객체 하나만 선택한다. */
	void ApplyViewportPick(EditorSelection& selection, GameObject& pickedObject, bool isToggle)
	{
		if (isToggle) { selection.ToggleSelection(&pickedObject); }
		else { selection.Select(&pickedObject); }
	}

	/**
	 * 뷰포트 좌클릭으로 선택을 바꾼다. 아이콘, 메시 순으로 찾고 둘 다 없으면 선택을 해제한다. Ctrl 클릭이면 해제하지 않는다.
	 * 에디터에서 숨긴 객체와 꺼진 객체는 고르지 않는다. 아이콘은 ViewportPanel이 그 객체들을 이미 뺀 목록에서 찾는다.
	 */
	void SelectFromViewportClick(World& world, EditorSelection& selection, const EditorVisibility& visibility, const ViewportPickClick& click, const CameraViewInfo& camera)
	{
		// 아이콘은 메시 위에 그려지므로 먼저 본다.
		if (click.iconObjectID.has_value())
		{
			GameObject* iconObject = world.FindGameObject(*click.iconObjectID);
			if (iconObject != nullptr)
			{
				ApplyViewportPick(selection, *iconObject, click.isToggle);
				return;
			}
		}

		// 선분을 만들지 못하면 선택을 그대로 둔다.
		const std::optional<PickSegment> segment = BuildPickSegment(click, camera);
		if (!segment.has_value()) { return; }

		GameObject* pickedObject = PickGameObject(world, visibility, *segment);
		if (pickedObject != nullptr)
		{
			ApplyViewportPick(selection, *pickedObject, click.isToggle);
		}
		else if (!click.isToggle)
		{
			// Ctrl로 여러 개를 고르다 빈 곳을 눌러도 선택이 사라지지 않게 한다.
			selection.ClearSelection();
		}
	}

	/** mesh의 모든 정점이 카메라 앞에 있고 box 사각형(경계 포함) 안에 그려지면 true다. worldViewProjection은 객체의 월드, 뷰, 투영을 곱한 행렬이다. */
	bool IsMeshInsideBox(const StaticMesh& mesh, const Matrix4x4& worldViewProjection, const ViewportBoxSelect& box)
	{
		const Matrix4x4& m = worldViewProjection;
		for (const MeshVertex& vertex : mesh.vertices)
		{
			// 행 벡터 규약이라 (x, y, z, 1) * m이 클립 좌표다. w는 카메라 앞쪽 거리로, 0 이하면 카메라 뒤다.
			const Vector3& p = vertex.position;
			const float clipX = p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0];
			const float clipY = p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1];
			const float clipZ = p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2];
			const float clipW = p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3];
			if (!std::isfinite(clipW) || clipW <= 0.0f) { return false; }

			const float ndcZ = clipZ / clipW;
			if (!(ndcZ >= 0.0f && ndcZ <= 1.0f)) { return false; }

			const float u = (clipX / clipW + 1.0f) * 0.5f;
			const float v = (1.0f - clipY / clipW) * 0.5f;
			const bool isInsideU = u >= box.minUV.x && u <= box.maxUV.x;
			const bool isInsideV = v >= box.minUV.y && v <= box.maxUV.y;
			if (!(isInsideU && isInsideV)) { return false; }
		}
		return true;
	}

	/**
	 * 사각형 안의 객체를 World 순서대로 돌려준다. 메시가 있으면 모든 메시의 정점이 사각형 안이어야 하고(Unreal의 Strict 박스 선택과 같은 기준),
	 * 아이콘 중심이 사각형 안이어도 고른다. 가려졌는지는 보지 않는다. 클릭 선택과 같이 스킨 메시, 에디터에서 숨긴 객체와 꺼진 객체는 건너뛴다.
	 * 투영 행렬을 만들 수 없으면 std::nullopt다.
	 */
	std::optional<std::vector<GameObject*>> FindGameObjectsInBox(World& world, const EditorVisibility& visibility, const ViewportBoxSelect& box, const CameraViewInfo& camera)
	{
		Matrix4x4 projection;
		if (!camera.CalculateProjectionMatrix(box.aspectRatio, projection)) { return std::nullopt; }
		const Matrix4x4 viewProjection = camera.CalculateViewMatrix() * projection;

		std::vector<GameObject*> found;
		for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
		{
			if (object->IsPendingDestroy()) { continue; }
			if (visibility.IsHidden(*object) || !object->IsActiveInHierarchy()) { continue; }

			const bool isIconInside = std::ranges::find(box.iconObjectIDs, object->GetObjectID()) != box.iconObjectIDs.end();
			bool hasMesh = false;
			bool areMeshesInside = true;
			if (const TransformComponent* transform = object->GetComponent<TransformComponent>())
			{
				const Matrix4x4 worldViewProjection = transform->GetWorldMatrix() * viewProjection;
				for (const std::unique_ptr<Component>& component : object->GetComponents())
				{
					const StaticMeshComponent* meshComponent = dynamic_cast<const StaticMeshComponent*>(component.get());
					if (meshComponent == nullptr) { continue; }
					const std::shared_ptr<const StaticMesh>& mesh = meshComponent->GetStaticMesh();
					if (!IsAssetUsable(mesh) || mesh->vertices.empty() || !mesh->skinWeights.empty()) { continue; }

					hasMesh = true;
					if (!IsMeshInsideBox(*mesh, worldViewProjection, box))
					{
						areMeshesInside = false;
						break;
					}
				}
			}

			if ((hasMesh && areMeshesInside) || isIconInside) { found.push_back(object.get()); }
		}
		return found;
	}

	/** 뷰포트에서 끌어 그린 사각형으로 선택을 바꾼다. 투영 행렬을 만들 수 없으면 선택을 그대로 둔다. */
	void SelectFromViewportBox(World& world, EditorSelection& selection, const EditorVisibility& visibility, const ViewportBoxSelect& box, const CameraViewInfo& camera)
	{
		const std::optional<std::vector<GameObject*>> found = FindGameObjectsInBox(world, visibility, box, camera);
		if (!found.has_value()) { return; }

		switch (box.mode)
		{
		case ViewportBoxSelectMode::Replace:
			// 비운 선택에 넣으므로 ToggleSelection은 항상 끝에 더하고, 마지막 객체가 대표 객체가 된다.
			selection.ClearSelection();
			for (GameObject* object : *found) { selection.ToggleSelection(object); }
			break;
		case ViewportBoxSelectMode::Add:
			for (GameObject* object : *found)
			{
				if (!selection.IsSelected(object)) { selection.ToggleSelection(object); }
			}
			break;
		case ViewportBoxSelectMode::Remove:
			for (GameObject* object : *found)
			{
				if (selection.IsSelected(object)) { selection.ToggleSelection(object); }
			}
			break;
		}
	}

	/**
	 * 도킹 공간을 오른쪽 Inspector, 아래 Content Browser, 왼쪽 Hierarchy와 가운데 Viewport로 나눈다.
	 * 비율은 viewport 작업 영역 기준이다. viewportWindowName은 가운데에 둘 장면 창의 이름이다.
	 */
	void BuildDefaultDockLayout(ImGuiID dockSpaceID, const ImGuiViewport& viewport, const char* viewportWindowName)
	{
		ImGui::DockBuilderAddNode(dockSpaceID, ImGuiDockNodeFlags_DockSpace);
		// 나누기 전에 크기를 정해야 나눈 비율이 정확하다.
		ImGui::DockBuilderSetNodeSize(dockSpaceID, viewport.WorkSize);

		// 나눌 때마다 centerID는 남은 칸으로 바뀌고, 마지막에 남은 칸에 Viewport를 배치한다.
		ImGuiID centerID = dockSpaceID;
		const ImGuiID rightID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Right, 0.25f, nullptr, &centerID);
		const ImGuiID bottomID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Down, 0.3f, nullptr, &centerID);
		// 남은 폭은 전체의 75%이므로 전체의 20%가 되도록 0.2 / 0.75를 사용한다.
		const ImGuiID leftID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Left, 0.2f / 0.75f, nullptr, &centerID);

		// 남은 가운데 칸의 위쪽을 버튼 한 줄 높이만큼 떼어 툴바를 둔다. 가운데 칸 높이는 전체의 70%다.
		const float toolbarHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f;
		const float toolbarRatio = toolbarHeight / (viewport.WorkSize.y * 0.7f);
		const ImGuiID toolbarID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Up, toolbarRatio, nullptr, &centerID);
		// 탭 막대가 있으면 버튼 한 줄보다 칸이 커지므로 숨긴다.
		ImGui::DockBuilderGetNode(toolbarID)->LocalFlags |= ImGuiDockNodeFlags_NoTabBar;

		ImGui::DockBuilderDockWindow(PlayToolbarWindowName, toolbarID);
		ImGui::DockBuilderDockWindow(InspectorPanel::WindowName, rightID);
		ImGui::DockBuilderDockWindow(ContentBrowserPanel::WindowName, bottomID);
		ImGui::DockBuilderDockWindow(HierarchyPanel::WindowName, leftID);
		ImGui::DockBuilderDockWindow(viewportWindowName, centerID);
		ImGui::DockBuilderFinish(dockSpaceID);
	}
}

bool EditorApplication::OnInitialize(Engine& inEngine)
{
	engine = &inEngine;

	// 에디터 표시를 먼저 등록해야 게임 표시보다 아이콘 우선순위가 앞선다.
	if (!RegisterEditorComponentVisualizers(componentVisualizers))
	{
		Log::Write(LogLevel::Error, "Editor", "Component visualizer registration failed");
		return false;
	}

	// Edit World와 Play World를 담을 칸을 엔진에서 받아 세션에 넘긴다. 칸은 엔진이 소유한다.
	WorldContext& editContext = engine->CreateWorldContext();
	WorldContext& playContext = engine->CreateWorldContext();
	worldSession = std::make_unique<EditorWorldSession>(editContext, playContext, undoRedo, selection);

	// 뷰포트 창을 최대 개수만큼 미리 만든다. 뷰포트는 엔진에 넘겨 엔진이 소유하고, 여기서는 빌려 쓴다.
	// 닫힌 창은 렌더 타깃을 준비하지 않으므로 그려지지 않는다.
	for (int i = 0; i < MaxViewportCount; ++i)
	{
		ViewportSlot& slot = viewportSlots[i];
		std::unique_ptr<EditorViewport> viewport = std::make_unique<EditorViewport>(selection, visibility, i);
		slot.viewport = viewport.get();
		engine->AddViewport(std::move(viewport));
		slot.panel = std::make_unique<ViewportPanel>(i);
		slot.isOpen = i == 0;
	}

	// 위젯 디자이너 미리보기용 칸이다. 위젯 층만 쓰므로 갱신하지 않고 BeginPlay도 부르지 않는다.
	WorldContext& widgetPreviewContext = engine->CreateWorldContext();
	widgetPreviewContext.SetRunning(false);
	widgetPreviewContext.SetWorld(std::make_unique<World>());
	std::unique_ptr<WidgetPreviewViewport> widgetPreviewViewport = std::make_unique<WidgetPreviewViewport>();
	widgetPreviewViewport->SetWorldContext(&widgetPreviewContext);
	widgetDesignerPanel.Initialize(widgetPreviewContext, *widgetPreviewViewport, undoRedo);
	engine->AddViewport(std::move(widgetPreviewViewport));

	// 실패해도 드롭만 못 쓸 뿐이므로 계속한다. 실패 이유는 창이 로그로 남긴다.
	if (!inEngine.SetFileDropEnabled(true))
	{
		Log::Write(LogLevel::Warning, "Editor", "File drop is disabled");
	}

	// Engine이 Run 초기화에서 ImGui Context를 만든 뒤 호출하므로 UI 호출이 아닌 설정 변경은 여기서 할 수 있다.
	// 패널을 탭과 칸으로 붙일 수 있게 한다. 렌더러가 창 밖 출력을 지원하지 않아 멀티 뷰포트는 켜지 않는다.
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	// 떠 있는 창은 본문을 끌어도 움직이므로, 떠 있는 Viewport에서 선택 사각형을 끌면 창이 따라 움직인다. 제목 막대로만 옮기게 한다.
	ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly = true;
	LoadEditorFont();

	if (!selection.SetWorld(worldSession->GetEditWorld())) { return false; }

	// 파일시스템 탐색만 초기화하므로 ImGui Context나 프레임은 필요하지 않다.
	if (!contentBrowserPanel.Initialize())
	{
		return false;
	}

	layoutIniPath = ResolveLayoutIniPath();
	if (!layoutIniPath.empty())
	{
		ImGui::GetIO().IniFilename = layoutIniPath.c_str();
	}

	return true;
}

void EditorApplication::OnCloseRequested(Engine&)
{
	// UI 파일, 맵 순서로 묻고 끝낸다. 끝내기는 OnInitialize에서 받은 engine 멤버로 요청한다.
	StartAction(PendingActionType::Exit);
}

void EditorApplication::OnUpdate(const InputState& input, float deltaTime)
{
	ProcessPlayRequest();
	ProcessUndoRequest();
	ProcessRedoRequest();
	ProcessSaveRequest();
	ProcessWidgetSaveRequest();
	ProcessUnsavedChangesChoice();
	ProcessLevelOpenRequest();
	ProcessWidgetOpenRequest();
	ProcessWidgetCloseRequest();
	ProcessMaterialOpenRequest();
	ProcessParticleEffectOpenRequest();
	ProcessReimportRequest();
	ProcessCreatePrefabRequest();
	ProcessApplyPrefabRequest();

	// Play World의 갱신은 엔진이 OnUpdate 뒤에 한다. 일시정지는 세션이 칸을 멈춰서 한다.

	// 지금 보여 줄 칸을 매 프레임 맞춘다. Play 중이면 모든 창이 같은 Play 칸, 아니면 Edit 칸을 본다.
	// 일시정지도 Play 중으로 보아 게임 창을 유지한다.
	const bool isPlaying = worldSession->GetPlayState() != EditorPlayState::Editing;
	// 편집 World는 엔진이 갱신하지 않으므로 파티클 미리보기 시간만 에디터가 흘린다. 일시정지한 Play World는 흘리지 않는다.
	if (!isPlaying) { worldSession->GetEditWorld()->GetRenderScene().AdvanceParticleTime(deltaTime); }
	for (int i = 0; i < MaxViewportCount; ++i)
	{
		ViewportSlot& slot = viewportSlots[i];
		slot.viewport->SetWorldContext(&worldSession->GetActiveContext());
		if (!isPlaying) { slot.viewport->SetPlayRole(EditorViewportPlayRole::Editing); }
		else if (i == playViewportIndex) { slot.viewport->SetPlayRole(EditorViewportPlayRole::GameView); }
		else { slot.viewport->SetPlayRole(EditorViewportPlayRole::EditorView); }

		if (slot.viewport->UpdateCamera(input, deltaTime))
		{
			engine->SetCursorMode(CursorMode::Visible);
		}
	}
}

void EditorApplication::OnGui()
{
	// F11은 창 모드와 테두리 없는 전체 화면을 오간다. 어느 패널에 포커스가 있어도 받는다.
	if (ImGui::IsKeyPressed(ImGuiKey_F11, false))
	{
		const bool windowed = engine->GetWindowMode() == WindowMode::Windowed;
		engine->SetWindowMode(windowed ? WindowMode::WindowedFullscreen : WindowMode::Windowed);
	}

	ImGuizmo::BeginFrame();

	// 메뉴 막대가 창 위쪽을 먼저 차지해야 아래 도킹 공간과 기본 배치가 그 아래 영역(WorkPos, WorkSize)을 기준으로 잡힌다.
	DrawMainMenuBar();

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImGuiID dockSpaceID = ImGui::GetID("EditorDockSpace");

	// ImGui가 첫 프레임을 시작할 때 ini를 읽는다. 복원된 도킹 노드가 없을 때만 기본 배치를 만든다.
	if (ImGui::DockBuilderGetNode(dockSpaceID) == nullptr)
	{
		BuildDefaultDockLayout(dockSpaceID, *viewport, viewportSlots[0].panel->GetWindowName());
	}

	// 엔진 창 전체를 패널을 붙일 수 있는 도킹 공간으로 만든다. 패널보다 먼저 매 프레임 호출한다.
	// 가운데 도킹 창이 없을 때는 뒤의 화면이 보이고 입력도 통과하게 한다.
	ImGui::DockSpaceOverViewport(dockSpaceID, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

	DrawPlayToolbar();
	// World가 없어도 창을 닫을 수 있게 world 확인보다 먼저 그린다.
	unsavedChangesDialog.Draw();

	World* world = worldSession->GetActiveWorld();
	// 창마다 이번 프레임에 놓인 프리팹 경로다. 아래 프리팹 처리에서 읽는다.
	std::array<std::optional<std::string>, MaxViewportCount> droppedPrefabPaths;
	for (int i = 0; i < MaxViewportCount; ++i)
	{
		ViewportSlot& slot = viewportSlots[i];
		// 닫힌 창도 비워야 지난 프레임 값으로 그려지거나 입력을 받지 않는다.
		slot.viewport->ResetPanelFrameState();
		if (!slot.isOpen) { continue; }

		// 처음 여는 창은 0번 창이 붙은 칸에 탭으로 붙인다. 저장된 배치가 있으면 그 배치를 따른다.
		if (i > 0) { ImGui::SetNextWindowDockID(viewportSlots[0].panel->GetDockID(), ImGuiCond_FirstUseEver); }
		if (shouldFocusPlayViewport && i == playViewportIndex)
		{
			ImGui::SetNextWindowFocus();
			shouldFocusPlayViewport = false;
		}
		droppedPrefabPaths[i] = slot.panel->Draw(*slot.viewport, gizmoSettings, i == 0 ? nullptr : &slot.isOpen, selection, visibility, world);

		if (slot.viewport->TryBeginCameraControl(slot.panel->WasImageCameraPressed()))
		{
			engine->SetCursorMode(CursorMode::Captured);
		}
		if (slot.viewport->IsPanelFocused()) { activeViewportIndex = i; }
		// 닫기 버튼을 누른 프레임이다.
		if (!slot.isOpen) { HandleViewportClosed(i); }
	}

	if (world == nullptr) { return; }

	// 글자 입력 중이 아니면 어느 창에 초점이 있어도 받는다. 카메라를 조작하는 동안은 무시한다.
	if (ImGui::Shortcut(ImGuiKey_F, ImGuiInputFlags_RouteGlobal) && !IsAnyViewportCameraActive())
	{
		if (const GameObject* selected = selection.GetSelectedGameObject())
		{
			FocusViewportOnGameObject(*selected);
		}
	}

	// 글자 입력 중에는 ImGui 입력 칸이 키를 가져가지만, 선택 편집은 실수 피해가 커서 한 번 더 막는다. 카메라나 기즈모 조작 중에는 무시한다.
	// 전역 단축키는 모달 창이 떠 있어도 반응하므로, 모달 창이 답을 기다리는 동안 뒤쪽 장면을 바꾸지 않게 막는다.
	const bool canEditSelection = !ImGui::GetIO().WantTextInput && ImGui::GetTopMostPopupModal() == nullptr
		&& !IsAnyViewportCameraActive() && !ImGuizmo::IsUsingAny();

	// 아래의 DestroyPendingGameObjects보다 먼저 표시하므로 같은 프레임에 지워진다.
	if (canEditSelection && ImGui::Shortcut(ImGuiKey_Delete, ImGuiInputFlags_RouteGlobal))
	{
		// 선택된 폴더도 함께 지운다(안의 내용은 상위 폴더로). 같은 프레임에 바꾸므로 Undo 기록은 하나다.
		bool didDelete = DestroySelectedGameObjects(selection);
		if (HierarchyPanel::DeleteSelectedFolders(*world, selection)) { didDelete = true; }
		if (didDelete) { worldSession->NotifyWorldModified(*world); }
	}

	// 결과와 실패 이유는 세션이 로그로 남긴다. 붙여넣기는 Hierarchy를 그리기 전이라 같은 프레임에 목록에 보인다.
	if (canEditSelection && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C, ImGuiInputFlags_RouteGlobal))
	{
		worldSession->CopySelectedGameObjects(selection);
	}
	if (canEditSelection && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_V, ImGuiInputFlags_RouteGlobal))
	{
		worldSession->PasteCopiedGameObjects(selection);
	}
	if (canEditSelection && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D, ImGuiInputFlags_RouteGlobal))
	{
		worldSession->DuplicateSelectedGameObjects(selection);
	}

	// Play 중 게임 창에 초점이 있으면 QWER은 게임 입력이므로 모드를 바꾸지 않는다.
	const bool isGameViewFocused = worldSession->GetPlayState() != EditorPlayState::Editing
		&& viewportSlots[playViewportIndex].viewport->IsPanelFocused();
	if (canEditSelection && !isGameViewFocused)
	{
		if (ImGui::Shortcut(ImGuiKey_Q, ImGuiInputFlags_RouteGlobal)) { gizmoSettings.mode = ViewportGizmoMode::Select; }
		if (ImGui::Shortcut(ImGuiKey_W, ImGuiInputFlags_RouteGlobal)) { gizmoSettings.mode = ViewportGizmoMode::Move; }
		if (ImGui::Shortcut(ImGuiKey_E, ImGuiInputFlags_RouteGlobal)) { gizmoSettings.mode = ViewportGizmoMode::Rotate; }
		if (ImGui::Shortcut(ImGuiKey_R, ImGuiInputFlags_RouteGlobal)) { gizmoSettings.mode = ViewportGizmoMode::Scale; }
	}

	// 창마다 기즈모 편집, 프리팹 드롭, 클릭과 사각형 선택을 그 창의 카메라로 처리한다.
	for (int i = 0; i < MaxViewportCount; ++i)
	{
		const ViewportSlot& slot = viewportSlots[i];
		// 그리지 않은 창의 패널에는 지난 결과가 남아 있으므로 읽지 않는다.
		if (!slot.isOpen) { continue; }
		const ViewportPanel& viewportPanel = *slot.panel;
		const EditorViewport& editorViewport = *slot.viewport;
		const std::optional<std::string>& droppedPrefabPath = droppedPrefabPaths[i];

		// 패널은 넘겨받은 World가 Play World인지 모른다. 판단은 세션이 한다.
		if (viewportPanel.DidModifyWorld()) { worldSession->NotifyWorldModified(*world); }

		// Play World에 만든 객체는 Stop 때 사라지므로 편집으로 착각하지 않게 막는다.
		if (droppedPrefabPath.has_value() && worldSession->GetPlayState() != EditorPlayState::Editing)
		{
			Log::Write(LogLevel::Warning, "Editor", "Stop play before placing a prefab");
		}
		else if (droppedPrefabPath.has_value())
		{
			const std::shared_ptr<const Prefab> prefab = AssetManager::Get().LoadPrefab(*droppedPrefabPath);
			if (prefab == nullptr)
			{
				Log::Write(LogLevel::Warning, "Editor", "Failed to load the dropped prefab");
			}
			else
			{
				GameObject* root = InstantiatePrefab(*world, *prefab, PrefabPlacement{});
				if (root == nullptr)
				{
					Log::Write(LogLevel::Warning, "Editor", "Failed to instantiate the dropped prefab");
				}
				else
				{
					// 루트의 회전과 크기는 Prefab 값을 유지하고 위치만 원점에 둔다.
					root->GetComponent<TransformComponent>()->SetPosition(Vector3{ 0.0f, 0.0f, 0.0f });
					// 객체가 생겼으므로 저장할 변경이다. 선택은 편집이 아니므로 선택 결과와 상관없이 알린다.
					worldSession->NotifyWorldModified(*world);
					if (!selection.Select(root))
					{
						Log::Write(LogLevel::Warning, "Editor", "Could not select the dropped prefab instance");
					}
				}
			}
		}
		else if (!editorViewport.IsCameraControlActive())
		{
			const std::optional<ViewportPickClick> click = viewportPanel.GetPickClick();
			if (click.has_value()) { SelectFromViewportClick(*world, selection, visibility, *click, editorViewport.GetCameraViewInfo()); }
			const std::optional<ViewportBoxSelect>& box = viewportPanel.GetBoxSelect();
			if (box.has_value()) { SelectFromViewportBox(*world, selection, visibility, *box, editorViewport.GetCameraViewInfo()); }
		}
	}

	// 프리팹 생성을 마친 뒤 World의 객체 목록을 순회한다.
	// Hierarchy에서 바뀐 선택을 같은 프레임의 Inspector가 읽도록 먼저 그린다.
	// Create Prefab 창은 콘텐츠 브라우저에서 보고 있는 폴더를 먼저 고른다. 브라우저는 뒤에 그리므로 지난 프레임의 폴더다.
	hierarchyPanel.SetDefaultPrefabFolder(contentBrowserPanel.GetCurrentDirectoryPath());
	// 콘텐츠 브라우저에 지난 프레임에 놓인 객체로 Create Prefab 창을 연다. 그사이 맵이 바뀌어 객체가 없으면 무시한다.
	if (const std::optional<ContentBrowserPrefabDrop> drop = contentBrowserPanel.TakePrefabDropRequest())
	{
		if (const GameObject* root = world->FindGameObject(drop->objectID)) { hierarchyPanel.OpenCreatePrefabPopup(*root, drop->folder); }
	}
	hierarchyPanel.Draw(*world, selection, visibility);
	// 패널은 넘겨받은 World가 Play World인지 모른다. 판단은 세션이 한다.
	if (hierarchyPanel.DidModifyWorld()) { worldSession->NotifyWorldModified(*world); }
	inspectorPanel.Draw(selection);
	if (inspectorPanel.DidModifyWorld()) { worldSession->NotifyWorldModified(*world); }

	// 콘텐츠 파일 선택은 패널 내부에서 관리하므로 EditorSelection을 전달하지 않는다.
	contentBrowserPanel.Draw(engine->GetFileDragState());
	// 놓일 폴더가 정해진 프레임에만 받는다. 엔진이 프레임마다 되돌리므로 매번 알린다.
	engine->SetFileDropAccepted(!contentBrowserPanel.GetFileDropDirectory().empty());

	statsPanel.Draw(*world, isStatsOpen);
	widgetDesignerPanel.Draw();
	materialEditorPanel.Draw();
	particleEditorPanel.Draw();

	// Inspector가 남긴 컴포넌트 추가 또는 제거를 패널 순회가 끝난 뒤 적용한다.
	const bool componentChangeApplied = inspectorPanel.ApplyPendingComponentChange(*world);
	if (componentChangeApplied) { worldSession->NotifyWorldModified(*world); }

	// 에디터의 객체 생성과 삭제 요청은 OnGui에서만 일어난다. 렌더 요청 전에 정리해 삭제 예정 객체가 그려지지 않게 한다.
	world->DestroyPendingGameObjects();
	if (worldSession->GetPlayState() == EditorPlayState::Editing &&
		!world->GetPhysicsScene().PrepareStaticBodies())
	{
		Log::Write(LogLevel::Warning, "Physics", "Failed to prepare one or more editor static bodies");
	}

	// 드래그나 글자 입력 중에는 미뤘다가 끝난 프레임에 한 번만 기록해, 조작 하나가 Undo 한 번이 되게 한다.
	const bool isEditInProgress = ImGuizmo::IsUsingAny() || ImGui::IsAnyItemActive();
	if (!isEditInProgress) { undoRedo.Record(); }
}

void EditorApplication::OnShutdown() noexcept
{
	for (const ViewportSlot& slot : viewportSlots)
	{
		// 조작 중에 종료되면 숨긴 커서가 남지 않도록 되돌린다.
		if (slot.viewport->StopCameraControl())
		{
			engine->SetCursorMode(CursorMode::Visible);
		}

		// 한 번도 연 적 없는 창은 등록한 렌더 타깃이 없어 바로 성공한다.
		if (!slot.viewport->ShutdownRenderTarget())
		{
			Log::Write(LogLevel::Error, "Editor", "Failed to request viewport render target release");
		}
	}

	contentBrowserPanel.ShutdownThumbnails();
	widgetDesignerPanel.Shutdown();

	selection.SetWorld(nullptr);
	worldSession.reset();

	// 뷰포트는 엔진이 종료 정리에서 파괴한다.
	for (ViewportSlot& slot : viewportSlots)
	{
		slot.viewport = nullptr;
	}
	engine = nullptr;
}

void EditorApplication::StartAction(PendingActionType type, std::string path)
{
	// 물을 대상은 시작할 때 한 번만 정한다. "저장 안 함"을 고른 대상을 다시 검사해 같은 질문이 반복되지 않게 한다.
	const bool needsWidget = type == PendingActionType::Exit || type == PendingActionType::OpenWidget || type == PendingActionType::CloseWidget;
	const bool needsLevel = type == PendingActionType::Exit || type == PendingActionType::OpenLevel;

	PendingAction action{ type, std::move(path), {} };
	if (needsWidget && widgetDesignerPanel.HasUnsavedChanges()) { action.remainingTargets.push_back(SaveTarget::Widget); }
	if (needsLevel && worldSession->HasUnsavedChanges()) { action.remainingTargets.push_back(SaveTarget::Level); }

	if (action.remainingTargets.empty())
	{
		// 새 작업을 바로 실행하므로 기다리던 작업은 버린다. 확인 창이 떠 있다면 그 답은 버려진다.
		pendingAction.reset();
		ContinuePendingAction(action);
		return;
	}

	// 보류 작업은 하나만 둔다. 이미 기다리는 작업이 있으면 새 작업으로 바꾸고 창도 새로 묻는다.
	pendingAction = std::move(action);
	AskNextTarget();
}

void EditorApplication::AskNextTarget()
{
	switch (pendingAction->remainingTargets.front())
	{
	case SaveTarget::Level:
		// 저장은 편집 중에만 되므로 Play를 먼저 끝낸다. 취소해도 Play로 돌아가지 않는다.
		worldSession->StopPlay(selection);
		unsavedChangesDialog.Open("'" + MakeLevelDisplayName(worldSession->GetLevelPath()) + "' 맵", CanSave());
		break;
	case SaveTarget::Widget:
	{
		// 디자이너는 World를 건드리지 않으므로 Play를 멈추지 않는다. UI 파일은 언제나 저장할 곳이 있다.
		// 경로는 UTF-8 글자이므로 마지막 구분자 뒤를 그대로 파일 이름으로 쓴다.
		const std::string& widgetPath = widgetDesignerPanel.GetRelativePath();
		const std::string fileName = widgetPath.substr(widgetPath.find_last_of("/\\") + 1);
		unsavedChangesDialog.Open("'" + fileName + "' UI 파일", true);
		break;
	}
	}
}

void EditorApplication::ProcessUnsavedChangesChoice()
{
	const std::optional<UnsavedChangesChoice> choice = unsavedChangesDialog.TakeChoice();
	if (!choice || !pendingAction) { return; }

	if (*choice == UnsavedChangesChoice::Cancel)
	{
		pendingAction.reset();
		return;
	}

	if (*choice == UnsavedChangesChoice::Save)
	{
		// 저장 실패의 이유는 저장 함수가 로그로 남긴다. 실패하면 다시 묻지 않고 작업을 취소한다.
		const SaveTarget target = pendingAction->remainingTargets.front();
		const bool saved = target == SaveTarget::Level ? SaveCurrentLevel() : widgetDesignerPanel.Save();
		if (!saved)
		{
			Log::Write(LogLevel::Warning, "Editor", "Cancelled the pending action because saving failed");
			pendingAction.reset();
			return;
		}
	}

	// 저장했거나 저장하지 않기로 한 대상을 빼고 다음 대상을 묻는다. 남은 대상이 없으면 작업을 실행한다.
	pendingAction->remainingTargets.erase(pendingAction->remainingTargets.begin());
	if (!pendingAction->remainingTargets.empty())
	{
		AskNextTarget();
		return;
	}
	const PendingAction action = std::move(*pendingAction);
	pendingAction.reset();
	ContinuePendingAction(action);
}

void EditorApplication::ContinuePendingAction(const PendingAction& action)
{
	switch (action.type)
	{
	case PendingActionType::OpenLevel:
		OpenRequestedLevel(action.path);
		break;
	case PendingActionType::Exit:
		engine->RequestExit();
		break;
	case PendingActionType::OpenWidget:
		// 실패 이유는 패널이 로그로 남기고, 열려 있던 파일은 그대로 둔다.
		widgetDesignerPanel.Open(action.path);
		break;
	case PendingActionType::CloseWidget:
		widgetDesignerPanel.Close();
		break;
	}
}

void EditorApplication::ProcessLevelOpenRequest()
{
	const std::optional<std::string> relativePath = contentBrowserPanel.TakeLevelOpenRequest();
	if (!relativePath) { return; }

	// 세션도 거절하지만, 원인을 알 수 있도록 먼저 안내한다. 요청은 꺼냈으므로 Stop 뒤에 다시 실행되지 않는다.
	if (worldSession->GetPlayState() != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before opening a map: " + *relativePath);
		return;
	}

	// 바로 열면 편집이 사라지므로 바뀐 내용이 있으면 답을 받을 때까지 미룬다.
	StartAction(PendingActionType::OpenLevel, *relativePath);
}

void EditorApplication::ProcessWidgetOpenRequest()
{
	// 디자이너는 Edit World와 Play World를 건드리지 않으므로 Play 중에도 연다.
	const std::optional<std::string> relativePath = contentBrowserPanel.TakeWidgetOpenRequest();
	if (!relativePath) { return; }

	// 고친 파일을 다시 더블클릭하면 디스크에서 다시 읽어 고친 내용을 잃지 않도록 창만 앞으로 가져온다.
	if (widgetDesignerPanel.HasUnsavedChanges() && *relativePath == widgetDesignerPanel.GetRelativePath())
	{
		widgetDesignerPanel.Focus();
		return;
	}
	StartAction(PendingActionType::OpenWidget, *relativePath);
}

void EditorApplication::ProcessMaterialOpenRequest()
{
	// 재질 편집은 World를 건드리지 않으므로 Play 중에도 연다. 실패 이유는 패널이 로그로 남긴다.
	const std::optional<std::string> relativePath = contentBrowserPanel.TakeMaterialOpenRequest();
	if (relativePath) { materialEditorPanel.Open(*relativePath); }
}

void EditorApplication::ProcessParticleEffectOpenRequest()
{
	// 효과 편집은 World를 건드리지 않으므로 Play 중에도 연다. 실패 이유는 패널이 로그로 남긴다.
	const std::optional<std::string> relativePath = contentBrowserPanel.TakeParticleEffectOpenRequest();
	if (relativePath) { particleEditorPanel.Open(*relativePath); }
}

void EditorApplication::ProcessWidgetSaveRequest()
{
	// 실패 이유는 패널이 로그로 남긴다.
	if (widgetDesignerPanel.TakeSaveRequest()) { widgetDesignerPanel.Save(); }
}

void EditorApplication::ProcessWidgetCloseRequest()
{
	if (widgetDesignerPanel.TakeCloseRequest()) { StartAction(PendingActionType::CloseWidget); }
}

bool EditorApplication::ReplacePlayLevel(const std::string& relativePath)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath) || !worldSession->ReplacePlayWorld(absolutePath, selection))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not load the next map in Play: " + relativePath);
		return false;
	}
	return true;
}

void EditorApplication::OpenRequestedLevel(const std::string& relativePath)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not resolve map path: " + relativePath);
		return;
	}

	if (!worldSession->OpenLevel(absolutePath, selection))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not open map: " + relativePath);
		return;
	}

	// 숨김은 맵에 저장하지 않으므로 맵을 새로 열면 모두 보이게 한다.
	visibility.Clear();
}

void EditorApplication::FocusViewportOnGameObject(const GameObject& gameObject)
{
	std::optional<AABB> bounds = CalculateSelectionBounds(gameObject);
	if (!bounds.has_value())
	{
		const TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		if (transform == nullptr) { return; }

		// 메시가 없는 객체를 볼 때 쓰는 상자의 절반 크기(cm)다.
		const Vector3 defaultExtent{ 50.0f, 50.0f, 50.0f };
		const Vector3 position = transform->GetWorldPosition();
		bounds = AABB{ position - defaultExtent, position + defaultExtent };
	}

	viewportSlots[activeViewportIndex].viewport->FocusOn(*bounds);
}

bool EditorApplication::IsAnyViewportCameraActive() const
{
	for (const ViewportSlot& slot : viewportSlots)
	{
		if (slot.viewport->IsCameraControlActive()) { return true; }
	}
	return false;
}

void EditorApplication::HandleViewportClosed(int index)
{
	if (viewportSlots[index].viewport->StopCameraControl())
	{
		engine->SetCursorMode(CursorMode::Visible);
	}
	if (activeViewportIndex == index) { activeViewportIndex = 0; }
}

void EditorApplication::ProcessCreatePrefabRequest()
{
	const std::optional<HierarchyCreatePrefabRequest> request = hierarchyPanel.TakeCreatePrefabRequest();
	if (!request) { return; }

	// 세션도 거절하지만, 원인을 알 수 있도록 먼저 안내한다. 요청은 꺼냈으므로 Stop 뒤에 다시 실행되지 않는다.
	if (worldSession->GetPlayState() != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before creating a prefab");
		return;
	}

	// 자세한 실패 이유는 CreatePrefabFromSubtree, ReplaceSubtreeWithInstance, SavePrefabFile이 로그로 남긴다.
	if (!worldSession->CreatePrefab(request->rootID, request->prefabPath, selection))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not create prefab: " + request->prefabPath);
		return;
	}
	Log::Write(LogLevel::Info, "Editor", "Created prefab: " + request->prefabPath);

	// 새 파일이 보이도록 목록을 다시 읽는다. 실패해도 Prefab은 이미 만들어졌으므로 경고만 남긴다.
	std::error_code refreshError;
	if (!contentBrowserPanel.Refresh(refreshError))
	{
		Log::Write(LogLevel::Warning, "Editor", "Could not refresh the content browser: " + refreshError.message());
	}
}

void EditorApplication::ProcessApplyPrefabRequest()
{
	// 두 패널의 요청을 매 프레임 모두 꺼내 다음 프레임에 남지 않게 한다. 한 프레임에 두 곳을 함께 누를 수 없으므로 있는 쪽 하나만 처리한다.
	const std::optional<ObjectID> hierarchyRequest = hierarchyPanel.TakeApplyPrefabRequest();
	const std::optional<ObjectID> inspectorRequest = inspectorPanel.TakeApplyPrefabRequest();
	const std::optional<ObjectID> rootID = hierarchyRequest ? hierarchyRequest : inspectorRequest;
	if (!rootID) { return; }

	// 세션도 거절하지만, 원인을 알 수 있도록 먼저 안내한다. 요청은 꺼냈으므로 Stop 뒤에 다시 실행되지 않는다.
	if (worldSession->GetPlayState() != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before applying a prefab");
		return;
	}

	// 자세한 실패 이유는 ApplyPrefab이 부르는 함수들이 로그로 남긴다.
	if (!worldSession->ApplyPrefab(*rootID, selection))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not apply the prefab instance");
		return;
	}

	ReleaseOldAssetObjects();
	Log::Write(LogLevel::Info, "Editor", "Applied the prefab instance to its prefab");
}

void EditorApplication::ProcessReimportRequest()
{
	const std::optional<std::string> relativePath = contentBrowserPanel.TakeReimportRequest();
	if (!relativePath) { return; }

	// 세션도 거절하지만, 원인을 알 수 있도록 먼저 안내한다. 요청은 꺼냈으므로 Stop 뒤에 다시 실행되지 않는다.
	if (worldSession->GetPlayState() != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before reimporting: " + *relativePath);
		return;
	}

	// 자세한 실패 이유는 ReimportAssetFile이 부르는 함수들이 로그로 남긴다.
	if (!worldSession->ReimportAssetFile(*relativePath, selection))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not reimport: " + *relativePath);
		return;
	}

	ReleaseOldAssetObjects();
	Log::Write(LogLevel::Info, "Editor", "Reimported: " + *relativePath);
}

void EditorApplication::ReleaseOldAssetObjects()
{
	// 복사본이 옛 에셋 객체와 옛 원본의 값을 쥐고 있어, 붙여넣으면 옛 내용이 다시 들어온다.
	inspectorPanel.ClearCopiedComponent();
	// 열린 편집 창이 옛 객체를 고치면 World의 새 객체에 보이지 않고, 파일을 옛 값으로 덮어쓴다.
	materialEditorPanel.ReopenAfterAssetReload();
	particleEditorPanel.ReopenAfterAssetReload();
}

void EditorApplication::DrawPlayToolbar()
{
	if (ImGui::Begin(PlayToolbarWindowName, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		const EditorPlayState state = worldSession->GetPlayState();
		const bool isPaused = state == EditorPlayState::Paused;
		const char* playLabel = isPaused ? "계속 실행###Play" : "실행###Play";
		constexpr const char* PauseLabel = "일시 정지";
		constexpr const char* StopLabel = "중지";

		// 세 버튼 너비(글자 + 좌우 여백)와 사이 간격 두 개를 더해 가운데에서 시작한다. 창이 좁으면 왼쪽부터 그린다.
		const ImGuiStyle& style = ImGui::GetStyle();
		const float buttonsWidth = ImGui::CalcTextSize(playLabel, nullptr, true).x + ImGui::CalcTextSize(PauseLabel).x + ImGui::CalcTextSize(StopLabel).x
			+ style.FramePadding.x * 6.0f + style.ItemSpacing.x * 2.0f;
		const float offset = (ImGui::GetContentRegionAvail().x - buttonsWidth) * 0.5f;
		if (offset > 0.0f) { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offset); }

		ImGui::BeginDisabled(state == EditorPlayState::Playing);
		if (ColoredButton(playLabel, ImVec4(0.20f, 0.55f, 0.25f, 1.0f)))
		{
			playRequest = isPaused ? EditorPlayRequest::Resume : EditorPlayRequest::Play;
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
		ImGui::BeginDisabled(state != EditorPlayState::Playing);
		if (ColoredButton(PauseLabel, ImVec4(0.70f, 0.50f, 0.15f, 1.0f))) { playRequest = EditorPlayRequest::Pause; }
		ImGui::EndDisabled();

		ImGui::SameLine();
		ImGui::BeginDisabled(state == EditorPlayState::Editing);
		if (ColoredButton(StopLabel, ImVec4(0.65f, 0.20f, 0.20f, 1.0f))) { playRequest = EditorPlayRequest::Stop; }
		ImGui::EndDisabled();
	}
	// Begin이 false를 반환해도 End는 항상 호출한다.
	ImGui::End();
}

bool EditorApplication::CanSave() const
{
	return worldSession->GetPlayState() == EditorPlayState::Editing && !worldSession->GetLevelPath().empty();
}

void EditorApplication::DrawMainMenuBar()
{
	if (!ImGui::BeginMainMenuBar()) { return; }

	// Ctrl+S는 어느 창에 초점이 있어도 받는다. 메뉴 항목 오른쪽의 "Ctrl+S"는 표시용 글자다.
	const bool canSave = CanSave();
	if (canSave && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal))
	{
		saveRequested = true;
	}

	// 글자 입력 칸에 커서가 있으면 ImGui의 글자 되돌리기가 먼저 받는다. Gizmo를 끄는 중이거나 저장 확인 창이 답을 기다리는 중에는 World를 바꾸지 않는다.
	const bool canReplaceWorld = !ImGuizmo::IsUsingAny() && !pendingAction.has_value();
	const bool canUndo = canReplaceWorld && undoRedo.CanUndo();
	const bool canRedo = canReplaceWorld && undoRedo.CanRedo();
	if (canUndo && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal))
	{
		undoRequested = true;
	}
	if (canRedo && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal))
	{
		redoRequested = true;
	}

	if (ImGui::BeginMenu("파일"))
	{
		if (ImGui::MenuItem("저장", "Ctrl+S", false, canSave)) { saveRequested = true; }
		ImGui::EndMenu();
	}

	if (ImGui::BeginMenu("편집"))
	{
		if (ImGui::MenuItem("실행 취소", "Ctrl+Z", false, canUndo)) { undoRequested = true; }
		if (ImGui::MenuItem("다시 실행", "Ctrl+Y", false, canRedo)) { redoRequested = true; }
		ImGui::EndMenu();
	}

	// 0번 창은 항상 열려 있으므로 나머지 창만 열고 닫는다.
	if (ImGui::BeginMenu("창"))
	{
		for (int i = 1; i < MaxViewportCount; ++i)
		{
			ViewportSlot& slot = viewportSlots[i];
			const bool wasOpen = slot.isOpen;
			ImGui::MenuItem(slot.panel->GetWindowName(), nullptr, &slot.isOpen);
			if (wasOpen && !slot.isOpen) { HandleViewportClosed(i); }
		}
		ImGui::Separator();
		ImGui::MenuItem(StatsPanel::WindowName, nullptr, &isStatsOpen);
		ImGui::EndMenu();
	}

	// 메뉴 막대 안의 Separator는 세로 줄로 그려진다. 이름에 %가 있어도 형식 문자로 읽지 않게 인자로 넘긴다.
	ImGui::Separator();
	const std::string levelName = MakeLevelDisplayName(worldSession->GetLevelPath());
	ImGui::TextDisabled("%s%s", levelName.c_str(), worldSession->HasUnsavedChanges() ? "*" : "");

	ImGui::EndMainMenuBar();
}

void EditorApplication::ProcessSaveRequest()
{
	if (!std::exchange(saveRequested, false)) { return; }
	// 결과는 SaveCurrentLevel이 로그로 알린다.
	SaveCurrentLevel();
}

void EditorApplication::ProcessUndoRequest()
{
	if (!std::exchange(undoRequested, false)) { return; }
	// 복원 실패의 이유는 RestoreWorld가 로그로 남긴다.
	if (!undoRedo.Undo())
	{
		Log::Write(LogLevel::Warning, "Editor", "Could not undo");
	}
}

void EditorApplication::ProcessRedoRequest()
{
	if (!std::exchange(redoRequested, false)) { return; }
	// 복원 실패의 이유는 RestoreWorld가 로그로 남긴다.
	if (!undoRedo.Redo())
	{
		Log::Write(LogLevel::Warning, "Editor", "Could not redo");
	}
}

bool EditorApplication::SaveCurrentLevel()
{
	// 세션도 거절하지만, 원인을 알 수 있도록 먼저 안내한다.
	if (worldSession->GetPlayState() != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Error, "Editor", "Stop play before saving the map");
		return false;
	}
	if (worldSession->GetLevelPath().empty())
	{
		Log::Write(LogLevel::Error, "Editor", "This map was not opened from a file, so there is nowhere to save it");
		return false;
	}

	const std::u8string pathText = worldSession->GetLevelPath().generic_u8string();
	const std::string pathString(pathText.begin(), pathText.end());
	// 저장 실패의 자세한 이유는 CaptureWorld, CollapsePrefabInstances, SaveLevelFile이 로그로 남긴다.
	if (!worldSession->SaveLevel())
	{
		Log::Write(LogLevel::Error, "Editor", "Could not save map: " + pathString);
		return false;
	}
	Log::Write(LogLevel::Info, "Editor", "Saved map: " + pathString);
	return true;
}

void EditorApplication::ProcessPlayRequest()
{
	const std::optional<EditorPlayRequest> request = std::exchange(playRequest, std::nullopt);
	if (!request.has_value()) { return; }

	switch (*request)
	{
	case EditorPlayRequest::Play:
		// 실패 이유는 Capture, Restore가 로그로 남긴다.
		if (!worldSession->StartPlay(selection))
		{
			Log::Write(LogLevel::Error, "Editor", "Could not start play");
			break;
		}
		// Play 버튼을 누르면 포커스가 툴바로 가므로, 그 전에 보던 창을 게임 창으로 삼고 포커스를 돌려준다.
		playViewportIndex = activeViewportIndex;
		shouldFocusPlayViewport = true;
		break;
	case EditorPlayRequest::Pause:
		worldSession->SetPaused(true);
		break;
	case EditorPlayRequest::Resume:
		worldSession->SetPaused(false);
		break;
	case EditorPlayRequest::Stop:
		worldSession->StopPlay(selection);
		break;
	}
}
