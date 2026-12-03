#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ContentSceneEditor.h"
#include "AssetManager.h"
#include "Audio/AudioSystem.h"
#include "BabyDollApplication.h"
#include "Component/LightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/EulerAngles.h"
#include "Engine.h"
#include "ObjectSoundComponent.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "World.h"
#include <algorithm>
#include <imgui.h>
#include <ImGuizmo.h>
#include <imgui_stdlib.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <rapidjson/document.h>
#include <charconv>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <cwctype>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

namespace
{
	std::string Utf8Path(const std::filesystem::path& path)
	{
		const auto value = path.generic_u8string();
		return {value.begin(), value.end()};
	}

	LRESULT CALLBACK BabyDollModelDrop(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR context)
	{
		if (message != WM_DROPFILES) { return DefSubclassProc(window, message, wParam, lParam); }
		const auto files = reinterpret_cast<HDROP>(wParam);
		auto& editor = *reinterpret_cast<ContentSceneEditor*>(context);
		POINT point{};
		const auto& area = editor.modelDropArea;
		if (DragQueryPoint(files, &point) && point.x >= area[0] && point.y >= area[1] && point.x < area[2] && point.y < area[3])
		{
			const UINT count = DragQueryFileW(files, 0xFFFFFFFF, nullptr, 0);
			for (UINT index = 0; index < count; ++index)
			{
				const UINT length = DragQueryFileW(files, index, nullptr, 0);
				std::wstring path(length + 1, L'\0');
				if (length && DragQueryFileW(files, index, path.data(), length + 1))
				{
					path.resize(length);
					editor.pendingModels.emplace_back(path);
				}
			}
		}
		DragFinish(files);
		return 0;
	}

	std::filesystem::path PickBabyDollModel(HWND owner)
	{
		std::wstring path(32768, L'\0');
		OPENFILENAMEW dialog{};
		dialog.lStructSize = sizeof(dialog);
		dialog.hwndOwner = owner;
		dialog.lpstrFilter = L"glTF models (*.gltf)\0*.gltf\0\0";
		dialog.lpstrFile = path.data();
		dialog.nMaxFile = static_cast<DWORD>(path.size());
		dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
		return GetOpenFileNameW(&dialog) ? std::filesystem::path(path.c_str()) : std::filesystem::path{};
	}

	std::filesystem::path LocalModelUri(std::string_view uri)
	{
		std::string decoded;
		for (std::size_t i = 0; i < uri.size(); ++i)
		{
			if (uri[i] != '%') { decoded += uri[i]; continue; }
			if (i + 2 >= uri.size()) { return {}; }
			unsigned byte{};
			const char* end = uri.data() + i + 3;
			const auto parsed = std::from_chars(uri.data() + i + 1, end, byte, 16);
			if (parsed.ec != std::errc{} || parsed.ptr != end) { return {}; }
			decoded += static_cast<char>(byte);
			i += 2;
		}
		const auto path = std::filesystem::path(std::u8string(decoded.begin(), decoded.end()));
		if (path.has_root_path() || decoded.find_first_of(":?#") != std::string::npos ||
			decoded.find('\0') != std::string::npos ||
			std::any_of(path.begin(), path.end(), [](const auto& part) { return part == ".."; })) { return {}; }
		return path.lexically_normal();
	}

	bool Under(const std::filesystem::path& path, const std::filesystem::path& folder)
	{
		const auto relative = path.lexically_relative(folder);
		return !relative.empty() && !relative.has_root_path() && *relative.begin() != "..";
	}
	struct Screen
	{
		Matrix4x4 view, projection;
		ImVec2 origin, size;
		std::optional<ImVec2> Project(const Vector3& p) const
		{
			const auto m = view * projection;
			const float x = p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0];
			const float y = p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1];
			const float w = p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3];
			if (w <= 0.01f)
			{
				return std::nullopt;
			}
			return ImVec2(origin.x + (x / w + 1) * size.x * 0.5f, origin.y + (1 - y / w) * size.y * 0.5f);
		}
		void Box(ImDrawList& draw, const Matrix4x4& matrix, const Vector3& half, ImU32 color) const
		{
			std::optional<ImVec2> points[8];
			for (int n = 0; n < 8; ++n)
			{
				points[n] = Project(matrix.TransformPoint({n & 1 ? half.x : -half.x, n & 2 ? half.y : -half.y, n & 4 ? half.z : -half.z}));
			}
			for (int n = 0; n < 8; ++n)
			{
				for (int bit : {1, 2, 4})
				{
					if (!(n & bit) && points[n] && points[n | bit])
					{
						draw.AddLine(*points[n], *points[n | bit], color, 1.5f);
					}
				}
			}
		}
		void Ring(ImDrawList& draw, const Vector3& center, float radius, ImU32 color) const
		{
			for (int plane = 0; plane < 3; ++plane)
			{
				for (int n = 0; n < 48; ++n)
				{
					const auto point = [&](int k)
					{const float a=k*6.2831853f/48;const float x=radius*std::cos(a),y=radius*std::sin(a);return center+(plane==0?Vector3{x,0,y}:plane==1?Vector3{x,y,0}:Vector3{0,x,y}); };
					auto a = Project(point(n)), b = Project(point(n + 1));
					if (a && b)
					{
						draw.AddLine(*a, *b, color);
					}
				}
			}
		}
		void GameplayBox(ImDrawList& draw, const Matrix4x4& matrix, const Vector3& low, const Vector3& high, ImU32 color) const
		{
			Vector3 a{1e9f, 1e9f, 1e9f}, b{-1e9f, -1e9f, -1e9f};
			for (int n = 0; n < 8; ++n)
			{
				const Vector3 p = matrix.TransformPoint({n & 1 ? high.x : low.x, n & 2 ? high.y : low.y, n & 4 ? high.z : low.z});
				a = {(std::min)(a.x, p.x), (std::min)(a.y, p.y), (std::min)(a.z, p.z)};
				b = {(std::max)(b.x, p.x), (std::max)(b.y, p.y), (std::max)(b.z, p.z)};
			}
			Box(draw, Matrix4x4::CreateTranslation((a + b) * 0.5f), (b - a) * 0.5f, color);
		}
	};
	const char* Icon(const ContentItem& item)
	{
		if (item.behavior == ContentBehavior::Key)
		{
			return "K";
		}
		if (item.behavior == ContentBehavior::Door)
		{
			return "D";
		}
		if (item.behavior == ContentBehavior::Hiding)
		{
			return "H";
		}
		if (item.behavior == ContentBehavior::Passage)
		{
			return "T";
		}
		if (IsContentKey(item))
		{
			return "K";
		}
		if (IsContentDoor(item))
		{
			return "D";
		}
		if (IsContentExit(item))
		{
			return "E";
		}
		switch (item.kind)
		{
		case ContentKind::PlayerStart:
			return "P";
		case ContentKind::MonsterStart:
			return "M";
		case ContentKind::Patrol:
			return "R";
		case ContentKind::Checkpoint:
			return "C";
		case ContentKind::Sound:
			return "S";
		case ContentKind::PointLight:
		case ContentKind::SpotLight:
			return "L";
		case ContentKind::Obstacle:
			return "X";
		case ContentKind::Ground:
			return "G";
		case ContentKind::Traversal:
			return "T";
		default:
			return "O";
		}
	}
	ImU32 Color(const ContentItem& item)
	{
		if (IsContentKey(item))
		{
			return item.source == "Silver key#0" ? IM_COL32(170, 215, 255, 255) : IM_COL32(255, 205, 65, 255);
		}
		if (IsContentDoor(item))
		{
			return IM_COL32(245, 130, 100, 255);
		}
		if (IsContentExit(item))
		{
			return IM_COL32(100, 245, 170, 255);
		}
		switch (item.kind)
		{
		case ContentKind::PlayerStart:
			return IM_COL32(80, 220, 140, 255);
		case ContentKind::MonsterStart:
			return IM_COL32(250, 90, 105, 255);
		case ContentKind::Patrol:
			return IM_COL32(230, 140, 230, 255);
		case ContentKind::Checkpoint:
			return IM_COL32(90, 195, 250, 255);
		case ContentKind::Sound:
			return IM_COL32(160, 150, 255, 255);
		case ContentKind::PointLight:
		case ContentKind::SpotLight:
			return IM_COL32(255, 220, 100, 255);
		default:
			return IM_COL32(170, 180, 190, 220);
		}
	}
	bool Triangle(const Vector3& origin, const Vector3& dir, const Vector3& a, const Vector3& b, const Vector3& c, float& distance)
	{
		const auto e = b - a, f = c - a, p = dir.Cross(f);
		const float det = e.Dot(p);
		if (std::abs(det) < 1e-7f)
		{
			return false;
		}
		const auto t = origin - a;
		const float u = t.Dot(p) / det;
		if (u < 0 || u > 1)
		{
			return false;
		}
		const auto q = t.Cross(e);
		const float v = dir.Dot(q) / det;
		if (v < 0 || u + v > 1)
		{
			return false;
		}
		distance = f.Dot(q) / det;
		return distance > 0;
	}
	std::string NextID(const ContentDocument& doc)
	{
		for (int n = 1;; ++n)
		{
			const std::string id = "new:" + std::to_string(n);
			if (std::none_of(doc.items.begin(), doc.items.end(), [&](const auto& i)
							 { return i.id == id; }))
			{
				return id;
			}
		}
	}
} // namespace

std::string ImportBabyDollModel(const std::filesystem::path& root, const std::filesystem::path& source, std::string& error)
{
	namespace fs = std::filesystem;
	fs::path created;
	try
	{
		error.clear();
		auto file = fs::canonical(source);
		auto ext = file.extension().wstring();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
		if (ext != L".gltf" || !fs::is_regular_file(file))
		{
			error = "Choose a .gltf model with external BIN and texture files.";
			return {};
		}
		const auto content = fs::canonical(root / "Game/Content");
		const auto parent = file.parent_path();
		std::ifstream input(file, std::ios::binary);
		const std::string json((std::istreambuf_iterator<char>(input)), {});
		rapidjson::Document document;
		if (document.Parse(json.c_str()).HasParseError() || !document.IsObject() ||
			!document.HasMember("asset") || !document["asset"].IsObject())
		{
			error = "Could not read the glTF model.";
			return {};
		}
		std::map<fs::path, fs::path> dependencies;
		for (const char* field : {"buffers", "images"})
		{
			if (!document.HasMember(field)) { continue; }
			const auto& rows = document[field];
			if (!rows.IsArray()) { error = "Invalid glTF resource list."; return {}; }
			for (const auto& row : rows.GetArray())
			{
				if (!row.IsObject() || !row.HasMember("uri") || !row["uri"].IsString())
				{
					error = "Use external BIN and texture files for this glTF.";
					return {};
				}
				const std::string uri(row["uri"].GetString(), row["uri"].GetStringLength());
				const auto decoded = LocalModelUri(uri);
				if (decoded.empty() || uri.find_first_of(":?#") != std::string::npos || uri.find('\0') != std::string::npos)
				{
					error = "glTF resources must be files in the model folder or its subfolders.";
					return {};
				}
				const auto raw = fs::path(std::u8string(uri.begin(), uri.end())).lexically_normal();
				const auto sourceAsset = fs::canonical(parent / (fs::is_regular_file(parent / raw) ? raw : decoded));
				if (!Under(sourceAsset, parent) || !fs::is_regular_file(sourceAsset) || raw == file.filename())
				{
					error = "Invalid glTF resource: " + uri;
					return {};
				}
				dependencies.emplace(raw, sourceAsset);
			}
		}
		if (Under(file, content) && file.extension() == L".gltf" &&
			std::all_of(dependencies.begin(), dependencies.end(),
				[&](const auto& resource) { return fs::exists(parent / resource.first); }))
		{
			return "Game/Content/" + Utf8Path(file.lexically_relative(content));
		}

		auto destination = content / "BabyDoll/ImportedModels";
		fs::create_directories(destination);
		destination = fs::canonical(destination);
		if (!Under(destination, content))
		{
			error = "The import folder must be inside Game/Content.";
			return {};
		}
		for (unsigned index = 1; created.empty(); ++index)
		{
			const auto candidate = destination / ("Model-" + std::to_string(index));
			if (fs::create_directory(candidate)) { created = candidate; }
		}
		for (const auto& [relative, original] : dependencies)
		{
			fs::create_directories((created / relative).parent_path());
			fs::copy_file(original, created / relative);
		}
		const auto filename = fs::path(file.filename()).replace_extension(L".gltf");
		fs::copy_file(file, created / filename);
		return "Game/Content/" + Utf8Path((created / filename).lexically_relative(content));
	}
	catch (const fs::filesystem_error& failure)
	{
		error = "Could not import model: " + failure.code().message();
		if (!created.empty())
		{
			std::error_code ignored;
			fs::remove_all(created, ignored);
		}
		return {};
	}
}

void ContentSceneEditor::EnableModelDrop()
{
	if (dropWindow) { return; }
	const auto window = static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw);
	if (window && SetWindowSubclass(window, BabyDollModelDrop, 1, reinterpret_cast<DWORD_PTR>(this)))
	{
		DragAcceptFiles(window, TRUE);
		dropWindow = window;
	}
}

void ContentSceneEditor::DisableModelDrop() noexcept
{
	if (const auto window = static_cast<HWND>(dropWindow))
	{
		DragAcceptFiles(window, FALSE);
		RemoveWindowSubclass(window, BabyDollModelDrop, 1);
		dropWindow = nullptr;
	}
	modelDropArea = {};
	pendingModels.clear();
}

bool BabyDollApplication::OpenContentMap(const std::filesystem::path& path)
{
	auto& e = *contentEditor;
	ContentDocument next;
	std::string error;
	if (!LoadContentDocument(path, next, error))
	{
		e.status = error;
		return false;
	}
	StopContentAudio();
	e.path = path;
	e.document = std::move(next);
	e.saved = EncodeContentDocument(e.document);
	e.history = {};
	e.interactionBefore.reset();
	e.clipboard.reset();
	e.Select("");
	e.filter.clear();
	e.camera.SetPosition({0, 1300, -2400});
	e.camera.SetRotation(Quaternion::CreateFromEulerAngles({25, 0, 0}));
	e.status = "Opened " + Utf8Path(path.filename());
	e.rebuild = true;
	e.beginTest = false;
	e.cameraControl = false;
	return true;
}

bool BabyDollApplication::RequestContentPlay()
{
	auto& e = *contentEditor;
	std::string error;
	if ((e.characterDraft && !ValidateBabyDollCharacters(*e.characterDraft, error)) || !ValidateContentPlay(error))
	{
		e.status = error;
		return false;
	}
	e.rebuild = true;
	e.beginTest = true;
	e.cameraControl = false;
	StopContentAudio();
	return true;
}

void BabyDollApplication::DrawContentEditor()
{
	auto& e = *contentEditor;
	ImGuizmo::BeginFrame();
	auto* viewport = ImGui::GetMainViewport();
	const auto origin = viewport->Pos, size = viewport->Size;
	const float left = (std::min)(270.0f, size.x * 0.23f), right = (std::min)(340.0f, size.x * 0.28f), top = 116.0f;
	const auto cameraView = e.camera.GetCameraViewInfo();
	Screen screen{cameraView.CalculateViewMatrix(), {}, origin, size};
	cameraView.CalculateProjectionMatrix(size.x / size.y, screen.projection);
	bool rebuild = false;
	bool requestCopy = false, requestPaste = false, requestDuplicate = false;
	const auto commit = [&](const ContentDocument& before)
	{e.history.Commit(before,e.document);rebuild=true; };
	const auto copySelection = [&]()
	{std::string error;e.status=e.CopySelection(error)?"Copied selection. Ctrl+V pastes the group.":error; };
	const auto paste = [&]()
	{std::string error;if(e.PasteSelection(error)){rebuild=true;e.status="Pasted and selected group.";}else{ e.status=error;
} };
	const auto duplicate = [&]()
	{std::string error;if(e.DuplicateSelection(error)){rebuild=true;e.status="Duplicated and selected group.";}else{ e.status=error;
} };
	const auto save = [&]()
	{std::string error;if(ValidateContentPlay(error,false)&&SaveContentDocument(e.path,e.document,error)){e.saved=EncodeContentDocument(e.document);e.status="Scene saved: "+e.path.filename().string();}else{ e.status=error;
} };
	const auto load = [&]()
	{
		ContentDocument next;
		std::string error;
		if (!LoadContentDocument(e.path, next, error)) { e.status = error; return; }
		if (next.independent != e.document.independent) { OpenContentMap(e.path); return; }
		e.saved = EncodeContentDocument(next);
		MergeNewContentDefaults(next, e.original);
		const auto before = e.document;
		e.document = std::move(next);
		commit(before);
		e.status = "Scene loaded. Undo restores the previous scene.";
	};
	const auto focus = [&](const ContentItem& i)
	{const Vector3 target=ContentWorldTransform(e,i).position;const auto r=Matrix4x4::CreateFromQuaternion(Quaternion::CreateFromEulerAngles({20,0,0}));e.camera.SetRotation(Quaternion::CreateFromEulerAngles({20,0,0}));e.camera.SetPosition(target-r.TransformPoint({0,0,650})+Vector3{0,100,0}); };
	const auto remove = [&]()
	{if(e.interactionBefore){e.history.Commit(*e.interactionBefore,e.document);e.interactionBefore.reset();}e.DeleteSelection();rebuild=true; };
	const auto undo = [&]()
	{if(e.interactionBefore){e.history.Commit(*e.interactionBefore,e.document);e.interactionBefore.reset();}if(e.history.Undo(e.document)){rebuild=true;e.status="Undo";} };
	const auto redo = [&]()
	{if(e.history.Redo(e.document)){rebuild=true;e.status="Redo";} };
	ImGui::SetNextWindowPos(origin);
	ImGui::SetNextWindowSize(ImVec2(size.x, top));
	const auto fixed = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
	ImGui::Begin("BabyDoll Scene Editor", nullptr, fixed | ImGuiWindowFlags_NoTitleBar);
	ImGui::SetNextItemWidth(210.0f);
	const auto mapName = Utf8Path(e.path.filename());
	bool confirmSwitch = false;
	if (ImGui::BeginCombo("##Open map", mapName.c_str()))
	{
		std::vector<std::filesystem::path> maps;
		std::error_code ec;
		for (std::filesystem::directory_iterator it(e.path.parent_path(), ec), end; !ec && it != end; it.increment(ec))
		{
			if (it->is_regular_file(ec) && Utf8Path(it->path().filename()).ends_with(".scene.json")) { maps.push_back(it->path()); }
		}
		std::sort(maps.begin(), maps.end());
		for (const auto& map : maps)
		{
			if (ImGui::Selectable(Utf8Path(map.filename()).c_str(), map == e.path) && map != e.path)
			{
				if (EncodeContentDocument(e.document) == e.saved) { OpenContentMap(map); }
				else { e.pendingMap = map; confirmSwitch = true; }
			}
		}
		ImGui::EndCombo();
	}
	if (confirmSwitch) { ImGui::OpenPopup("Switch map?"); }
	if (ImGui::BeginPopupModal("Switch map?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::TextUnformatted("The current map has unsaved changes.");
		if (ImGui::Button("Discard scene edits and open"))
		{
			OpenContentMap(e.pendingMap);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) { ImGui::CloseCurrentPopup(); }
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Save  Ctrl+S"))
	{
		save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Load"))
	{
		if (EncodeContentDocument(e.document) != e.saved)
		{
			ImGui::OpenPopup("Load saved scene?");
		}
		else
		{
			load();
		}
	}
	if (ImGui::BeginPopupModal("Load saved scene?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::TextUnformatted("Replace current edits? The change can be undone.");
		if (ImGui::Button("Load saved"))
		{
			load();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel"))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Undo"))
	{
		undo();
	}
	ImGui::SameLine();
	if (ImGui::Button("Redo"))
	{
		redo();
	}
	ImGui::SameLine();
	if (ImGui::Button("Play scene"))
	{
		RequestContentPlay();
	}
	ImGui::SameLine();
	if (ImGui::Button("Characters"))
	{
		if (!e.characterDraft) { e.characterDraft = BabyDollCharacters{playerCharacter, stitchCharacter}; }
		ImGui::OpenPopup("BabyDoll characters");
	}
	ImGui::SetNextWindowSize(ImVec2((std::min)(600.0f, size.x - 32), (std::min)(570.0f, size.y - 32)), ImGuiCond_Appearing);
	if (ImGui::BeginPopupModal("BabyDoll characters", nullptr, ImGuiWindowFlags_NoSavedSettings))
	{
		auto& draft = *e.characterDraft;
		ImGui::TextWrapped("Select a glTF in the Asset browser before opening this panel. Clips come from the selected model.");
		if (ImGui::BeginTabBar("Actors"))
		{
			for (const bool stitch : {false, true})
			{
				if (!ImGui::BeginTabItem(stitch ? "Stitch" : "Player")) { continue; }
				auto& character = stitch ? draft.stitch : draft.player;
				auto& model = e.characterModels[stitch ? 1 : 0];
				ImGui::TextWrapped("%s", character.IsCustom() ? character.modelPath.c_str() : "BabyDoll default model");
				ImGui::BeginDisabled(!e.assetPath.ends_with(".gltf"));
				if (ImGui::Button("Use selected browser model"))
				{
					const auto asset = AssetManager::Get().LoadModel(e.assetPath);
					if (asset)
					{
						if (character.modelPath != e.assetPath)
						{
							character = {};
							character.modelPath = e.assetPath;
							character.height = stitch ? 275.0f : 123.0f;
						}
						model = asset;
					}
					else { e.status = "Could not load the selected model."; }
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				if (ImGui::Button("Restore default")) { character = {}; model.reset(); }
				if (character.IsCustom())
				{
					if (!model) { model = AssetManager::Get().LoadModel(character.modelPath); }
					if (model)
					{
						ImGui::BeginChild("Character bindings", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 3));
						for (const char* role : BabyDollCharacterRoles(stitch))
						{
							const auto clip = character.clips.find(role);
							const bool required = std::string_view(role) == "idle" || std::string_view(role) == "walk" || std::string_view(role) == "run";
							const char* fallback = required ? "Required" : std::string_view(role) == "jog" ? "Use Walk / Run" : "Use Idle";
							if (ImGui::BeginCombo(role, clip == character.clips.end() ? fallback : clip->second.c_str()))
							{
								if (ImGui::Selectable(fallback, clip == character.clips.end())) { character.clips.erase(role); }
								for (const auto& animation : model->animations)
								{
									const auto& name = animation->GetName();
									if (name.empty() || animation->duration <= 0.0f ||
										std::count_if(model->animations.begin(), model->animations.end(), [&](const auto& other)
											{ return other->GetName() == name && other->duration > 0.0f; }) != 1) { continue; }
									if (ImGui::Selectable(name.c_str(), character.clips.contains(role) && character.clips.at(role) == name))
									{ character.clips[role] = name; }
								}
								ImGui::EndCombo();
							}
						}
						if (ImGui::BeginCombo(stitch ? "Caught camera anchor" : "Item hand anchor", character.anchorNode.empty() ? "Default" : character.anchorNode.c_str()))
						{
							if (ImGui::Selectable("Default", character.anchorNode.empty())) { character.anchorNode.clear(); }
							for (const auto& node : model->sceneNodes)
							{
								if (node.name.empty() || std::count_if(model->sceneNodes.begin(), model->sceneNodes.end(),
									[&](const auto& other) { return other.name == node.name; }) != 1) { continue; }
								if (ImGui::Selectable(node.name.c_str(), character.anchorNode == node.name)) { character.anchorNode = node.name; }
							}
							ImGui::EndCombo();
						}
						ImGui::DragFloat("Height (cm)", &character.height, 1, 10, 2000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
						ImGui::DragFloat("Facing yaw", &character.yaw, 1, -360, 360, "%.1f", ImGuiSliderFlags_AlwaysClamp);
						ImGui::DragFloat("Ground offset (cm)", &character.groundOffset, 1, -500, 500, "%.1f", ImGuiSliderFlags_AlwaysClamp);
						ImGui::EndChild();
					}
					else { ImGui::TextWrapped("The assigned model could not be loaded."); }
				}
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		if (ImGui::Button("Save characters"))
		{
			std::filesystem::path path;
			std::string error;
			const bool saved = Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/Characters.json", path) &&
				SaveBabyDollCharacters(path, draft, error);
			e.status = saved ? "Character settings saved." : error.empty() ? "Could not locate Characters.json." : error;
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) { ImGui::CloseCurrentPopup(); }
		ImGui::TextWrapped("%s", e.status.c_str());
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("V3 tuning"))
	{
		if (!e.playTuning) { e.playTuning = config; }
		ImGui::OpenPopup("Prototype tuning");
	}
	if (ImGui::BeginPopup("Prototype tuning"))
	{
		auto& tuning = *e.playTuning;
		const auto edit = [](const char* name, float& value, float step, float minimum, float maximum, const char* format)
		{
			ImGui::DragFloat(name, &value, step, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
		};
		ImGui::TextUnformatted("Play scene uses these values before saving.");
		edit("Stumble duration (s)", tuning.stumbleTime, 0.01f, 0.01f, 3, "%.2f");
		edit("Stumble speed (cm/s)", tuning.stumbleMashSpeed, 1, 1, 680, "%.0f");
		edit("Grip recovery (s/s)", tuning.gripRecoverRate, 0.1f, 0, 60, "%.1f");
		edit("Lure distance (cm)", tuning.lureDistance, 1, 1, 4000, "%.0f");
		edit("Lure duration (s)", tuning.lureDuration, 0.1f, 0.1f, 30, "%.1f");
		edit("Approach roar (cm, 0 = off)", tuning.approachRoarDistance, 1, 0, 3000, "%.0f");
		if (ImGui::Button("Save tuning"))
		{
			e.status = SavePrototypePlayTuning(tuning) ? "Tuning saved to Prototype.json." : "Could not save prototype tuning.";
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Discard edits"))
		{
			e.playTuning.reset();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	ImGui::Checkbox("Icons", &e.showIcons);
	ImGui::SameLine();
	ImGui::Checkbox("Selected bounds", &e.showBounds);
	ImGui::SameLine();
	ImGui::TextUnformatted(EncodeContentDocument(e.document) == e.saved ? "Saved" : "* Unsaved");
	if (ImGui::Checkbox("Hide roofs / upper slabs", &e.hideRoofs))
	{
		rebuild = true;
	}
	ImGui::SameLine();
	ImGui::TextUnformatted("RMB+WASD/QE fly | W/E/R transform | F focus | Del delete | Ctrl+D duplicate | Ctrl+C/V copy/paste");
	ImGui::TextWrapped("%s", e.status.empty() ? "P player  M monster  R patrol  C checkpoint  K key  D door  E exit  T traversal  S sound  L light  X collision  G ground" : e.status.c_str());
	ImGui::End();
	ImGui::SetNextWindowPos(ImVec2(origin.x, origin.y + top));
	ImGui::SetNextWindowSize(ImVec2(left, size.y - top));
	ImGui::Begin("Hierarchy / Create", nullptr, fixed);
	ImGui::InputText("Search", &e.filter);
	ImGui::Checkbox("Show deleted", &e.showDeleted);
	ImGui::SameLine();
	ImGui::Checkbox("Floor / grid", &e.showInfrastructure);
	if (ImGui::Button("Add..."))
	{
		ImGui::OpenPopup("Create content");
	}
	if (ImGui::BeginPopup("Create content"))
	{
		for (auto kind : {ContentKind::Box, ContentKind::Model, ContentKind::PointLight, ContentKind::SpotLight, ContentKind::Checkpoint, ContentKind::Sound, ContentKind::Patrol, ContentKind::Obstacle, ContentKind::Traversal, ContentKind::PlayerStart, ContentKind::MonsterStart, ContentKind::Ground, ContentKind::Exit})
		{
			if (kind == ContentKind::Exit && !e.document.independent) { continue; }
			const bool singleton = kind == ContentKind::PlayerStart || kind == ContentKind::MonsterStart || kind == ContentKind::Exit;
			const bool exists = singleton && std::any_of(e.document.items.begin(), e.document.items.end(), [&](const ContentItem& item)
														 { return item.enabled && item.kind == kind; });
			if (ImGui::MenuItem(ContentKindName(kind), nullptr, false, !exists))
			{
				ContentItem i;
				i.id = NextID(e.document);
				i.name = ContentKindName(kind);
				i.kind = kind;
				i.transform.position = {cameraView.position.x, 0, cameraView.position.z + 400};
				i.asset = (kind == ContentKind::Model || kind == ContentKind::Sound) ? e.assetPath : "";
				i.collision = kind == ContentKind::Box || kind == ContentKind::Obstacle;
				if (kind == ContentKind::Traversal)
				{
					i.order = 0;
					i.respawnOffset = {0, 640, 0};
					i.range = 180;
				}
				if (kind == ContentKind::Checkpoint)
				{
					i.halfExtents = {150, 100, 150};
				}
				if (kind == ContentKind::Exit) { i.halfExtents = {100, 30, 100}; }
				if (kind == ContentKind::Patrol)
				{
					i.order = static_cast<int>(e.document.items.size());
				}
				const auto before = e.document;
				e.Select(i.id);
				e.document.items.push_back(i);
				commit(before);
			}
		}
		ImGui::EndPopup();
	}
	ImGui::InputText("Asset path", &e.assetPath);
	ImGui::TextWrapped("For models, prefabs and WAV, use a repository-relative path or select an asset below.");
	if (e.assetPath.ends_with(".content.json") && ImGui::Button("Place content prefab"))
	{
		ContentItem instance;
		std::string error;
		const auto disk = Paths::FindDiskPath(e.assetPath);
		if (disk && LoadContentPrefab(*disk, instance, error))
		{
			const auto before = e.document;
			instance.id = NextID(e.document);
			instance.transform.position = {cameraView.position.x, 0, cameraView.position.z + 400};
			e.document.items.push_back(instance);
			e.Select(instance.id);
			commit(before);
		}
		else
		{
			e.status = error.empty() ? "Content prefab not found." : error;
		}
	}
	e.modelDropArea = {};
	if (ImGui::CollapsingHeader("Asset browser"))
	{
		e.EnableModelDrop();
		if (ImGui::Button("Import glTF..."))
		{
			auto source = PickBabyDollModel(static_cast<HWND>(viewport->PlatformHandleRaw));
			if (!source.empty()) { e.pendingModels.push_back(std::move(source)); }
		}
		ImGui::SameLine();
		const bool refresh = ImGui::Button("Refresh assets");
		if (refresh || e.assets.empty())
		{
			e.assets.clear();
			std::filesystem::path root;
			if (Paths::GetRootDirectory(root))
			{
				std::error_code ec;
				std::filesystem::recursive_directory_iterator it(root / "Game/Content", std::filesystem::directory_options::skip_permission_denied, ec), end;
				for (; it != end; it.increment(ec))
				{
					if (ec)
					{
						ec.clear();
						continue;
					}
					if (!it->is_regular_file(ec))
					{
						continue;
					}
					const auto path = it->path();
					const auto ext = path.extension().string();
					if (ext == ".gltf" || ext == ".wav" || path.filename().string().ends_with(".prefab.json") || path.filename().string().ends_with(".content.json"))
					{
						e.assets.push_back(Utf8Path(std::filesystem::relative(path, root)));
					}
				}
			}
		}
		for (const auto& source : e.pendingModels)
		{
			std::filesystem::path root;
			std::string error;
			const auto imported = Paths::GetRootDirectory(root) ? ImportBabyDollModel(root, source, error) : std::string{};
			if (imported.empty())
			{
				e.status = error.empty() ? "Could not locate the project content directory." : error;
				continue;
			}
			e.assetPath = imported;
			if (std::find(e.assets.begin(), e.assets.end(), imported) == e.assets.end()) { e.assets.insert(e.assets.begin(), imported); }
			e.status = "Model available in Asset browser: " + imported;
		}
		e.pendingModels.clear();
		const auto dropStart = ImGui::GetCursorScreenPos();
		ImGui::TextWrapped("Drop a .gltf from File Explorer here or into the list below.");
		ImGui::BeginChild("Assets", ImVec2(0, 150));
		for (const auto& path : e.assets)
		{
			if (!e.filter.empty() && path.find(e.filter) == std::string::npos)
			{
				continue;
			}
			ImGui::PushID(path.c_str());
			const auto filename = path.substr(path.find_last_of('/') + 1);
			if (ImGui::Selectable(filename.c_str(), e.assetPath == path))
			{
				e.assetPath = path;
			}
			if (ImGui::BeginDragDropSource())
			{
				ImGui::SetDragDropPayload("BABYDOLL_ASSET", path.c_str(), path.size() + 1);
				ImGui::TextUnformatted(path.c_str());
				ImGui::EndDragDropSource();
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
		const auto dropEnd = ImGui::GetItemRectMax();
		e.modelDropArea = {static_cast<long>(dropStart.x - origin.x), static_cast<long>(dropStart.y - origin.y),
			static_cast<long>(dropEnd.x - origin.x), static_cast<long>(dropEnd.y - origin.y)};
	}
	ImGui::Separator();
	ImGui::BeginChild("Items");
	for (const auto& i : e.document.items)
	{
		if (!e.showInfrastructure && e.filter.empty() && (i.name == "Floor" || i.name.find("floor grid") != std::string::npos))
		{
			continue;
		}
		if ((!ContentPlacementEnabled(e, i) && !e.showDeleted) || (!e.filter.empty() && i.name.find(e.filter) == std::string::npos && i.id.find(e.filter) == std::string::npos))
		{
			continue;
		}
		ImGui::PushID(i.id.c_str());
		ImGui::PushStyleColor(ImGuiCol_Text, ContentPlacementEnabled(e, i) ? ImGui::ColorConvertU32ToFloat4(Color(i)) : ImVec4(0.5f, 0.5f, 0.5f, 1));
		const std::string label = std::string("[") + Icon(i) + "] " + i.name + (ContentPlacementEnabled(e, i) ? "" : " (deleted/group hidden)");
		if (ImGui::Selectable(label.c_str(), e.IsSelected(i.id)))
		{
			e.Select(i.id, ImGui::GetIO().KeyShift, ImGui::GetIO().KeyCtrl);
			if (ImGui::IsMouseDoubleClicked(0))
			{
				focus(i);
			}
		}
		if (ImGui::BeginPopupContextItem("Object actions"))
		{
			if (!e.IsSelected(i.id))
			{
				e.Select(i.id);
			}
			if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
			{
				requestDuplicate = true;
			}
			if (ImGui::MenuItem("Copy", "Ctrl+C"))
			{
				requestCopy = true;
			}
			if (ImGui::MenuItem("Paste", "Ctrl+V", false, e.clipboard.has_value()))
			{
				requestPaste = true;
			}
			ImGui::EndPopup();
		}
		ImGui::PopStyleColor();
		ImGui::PopID();
	}
	ImGui::EndChild();
	ImGui::End();
	ImGui::SetNextWindowPos(ImVec2(origin.x + size.x - right, origin.y + top));
	ImGui::SetNextWindowSize(ImVec2(right, size.y - top));
	ImGui::Begin("Content Inspector", nullptr, fixed);
	const auto selectedItems = e.SelectionSnapshot();
	if (selectedItems.size() > 1)
	{
		ImGui::Text("%zu objects selected", selectedItems.size());
		ImGui::TextWrapped("Shift+click adds. Ctrl+click removes. Move applies one grid delta to the group. Rotate/Scale require one object.");
		if (ImGui::Button("Delete selected"))
		{
			remove();
		}
	}
	else if (auto* item = e.Selected())
	{
		auto& i = *item;
		const auto before = e.document;
		bool changed = false;
		ImGui::TextUnformatted(IsContentKey(i) ? "Quest key" : ContentKindName(i.kind));
		ImGui::TextDisabled("%s", i.id.c_str());
		if (const auto binding = e.bases.find(i.source); binding != e.bases.end() && binding->second.driverSource == "ground:4")
		{
			if (ImGui::Button("Select stair support region"))
			{
				for (const auto& region : e.document.items)
				{
					if (region.source == binding->second.driverSource)
					{
						e.Select(region.id);
						break;
					}
				}
			}
		}
		changed |= ImGui::InputText("Name", &i.name);
		changed |= ImGui::Checkbox("Enabled", &i.enabled);
		if (ImGui::Button("Focus"))
		{
			focus(i);
		}
		ImGui::SameLine();
		if (ImGui::Button("Delete"))
		{
			remove();
		}
		ImGui::SeparatorText("Transform (cm / degrees)");
		const Vector3 placementOffset = ContentWorldTransform(e, i).position - i.transform.position;
		Transform displayed = i.transform;
		displayed.position += placementOffset;
		changed |= ImGui::DragFloat3("Position", &displayed.position.x, 2.0f, -100000, 100000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
		const bool table = ((i.templateSource.empty() ? i.source : i.templateSource).starts_with("Hide table#") || IsContentKey(i) || IsContentDoor(i) || (IsContentExit(i) && i.kind != ContentKind::Exit) || i.kind == ContentKind::Traversal), start = i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart;
		const bool gate = IsContentDoor(i);
		ImGui::BeginDisabled((table && !gate) || i.kind == ContentKind::Ground);
		auto angles = displayed.rotation.ToEulerAngles();
		if (start || gate)
		{
			if (ImGui::DragFloat(gate ? "Door yaw" : "Facing yaw", &angles.yaw, 0.5f))
			{
				displayed.rotation = Quaternion::CreateFromEulerAngles({0, angles.yaw, 0});
				changed = true;
			}
		}
		else if (ImGui::DragFloat3("Rotation", &angles.pitch, 0.5f))
		{
			displayed.rotation = Quaternion::CreateFromEulerAngles(angles);
			changed = true;
		}
		ImGui::EndDisabled();
		ImGui::BeginDisabled(table || start);
		changed |= ImGui::DragFloat3("Scale", &displayed.scale.x, 0.01f, 0.001f, 1000, "%.3f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::EndDisabled();
		i.transform = displayed;
		i.transform.position = i.transform.position - placementOffset;
		if (const auto event = GetContentSoundEvent(i.behavior))
		{
			ImGui::SeparatorText("Sound gimmick");
			const auto& rules = objectSounds->rules;
			const auto rule = std::find_if(rules.begin(), rules.end(), [&](const auto& candidate)
				{ return candidate.objectID == event->kind && candidate.event == event->event; });
			const float defaultRadius = rule == rules.end() ? 0.0f : rule->radius;
			bool customRadius = i.sound.hearingRadius.has_value();
			if (ImGui::Checkbox("Override Stitch hearing radius", &customRadius))
			{
				if (customRadius) { i.sound.hearingRadius = defaultRadius; }
				else { i.sound.hearingRadius.reset(); }
				changed = true;
			}
			if (i.sound.hearingRadius)
			{
				changed |= ImGui::DragFloat("Hearing radius (cm)", &*i.sound.hearingRadius, 5, 0, 100000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			}
			else { ImGui::Text("Default hearing radius: %.0f cm", defaultRadius); }
			ImGui::TextWrapped("0 cm disables AI hearing for this placement. Playback volume is independent.");
			float percent = i.sound.volume * 100.0f;
			if (ImGui::DragFloat("Playback volume (%)", &percent, 1, 0, 100, "%.0f", ImGuiSliderFlags_AlwaysClamp))
			{
				i.sound.volume = percent / 100.0f;
				changed = true;
			}
			ImGui::TextWrapped("100%% uses the cue's normal level. 0%% mutes playback.");
			if (rule != rules.end()) { ImGui::Text("Default cue: %s", rule->sfxID.c_str()); }
			changed |= ImGui::InputText("Replacement WAV", &i.sound.wav);
			ImGui::BeginDisabled(!e.assetPath.ends_with(".wav"));
			if (ImGui::Button("Use browser WAV")) { i.sound.wav = e.assetPath; changed = true; }
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button("Use default WAV")) { i.sound.wav.clear(); changed = true; }
		}
		if (gate)
		{
			ImGui::SeparatorText("Door sound effects");
			ImGui::TextWrapped("Choose a mono WAV in the Asset browser, or enter its Game/Content path. Leave blank for the default.");
			const auto editWav = [&](const char* label, const char* button, std::string& path)
			{
				changed |= ImGui::InputText(label, &path);
				ImGui::BeginDisabled(!e.assetPath.ends_with(".wav"));
				if (ImGui::Button(button)) { path = e.assetPath; changed = true; }
				ImGui::EndDisabled();
			};
			editWav("Open WAV", "Use browser WAV for open", i.doorOpenWav);
			editWav("Close WAV", "Use browser WAV for close", i.doorCloseWav);
		}
		if (table)
		{
			ImGui::TextWrapped(IsContentKey(i) ? "Move the key to change its pickup position." : "Move this gameplay placement as a complete group.");
		}
		if (i.kind == ContentKind::Model || i.kind == ContentKind::Box || !i.source.empty() || !i.templateSource.empty())
		{
			ImGui::SeparatorText("Visual model replacement");
			changed |= ImGui::InputText("Replacement model", &i.visualAsset);
			if (ImGui::Button("Replace with browser model"))
			{
				if (!e.assetPath.ends_with(".content.json") && !e.assetPath.ends_with(".wav"))
				{
					i.visualAsset = e.assetPath;
					changed = true;
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Original visual"))
			{
				i.visualAsset.clear();
				changed = true;
			}
			if (!i.visualAsset.empty() || i.kind == ContentKind::Model)
			{
				changed |= ImGui::DragFloat3("Visual offset", &i.visualTransform.position.x, 1);
				auto rotation = i.visualTransform.rotation.ToEulerAngles();
				if (ImGui::DragFloat3("Visual rotation", &rotation.pitch, 0.5f))
				{
					i.visualTransform.rotation = Quaternion::CreateFromEulerAngles(rotation);
					changed = true;
				}
				changed |= ImGui::DragFloat3("Visual scale", &i.visualTransform.scale.x, 0.01f, 0.001f, 1000, "%.3f", ImGuiSliderFlags_AlwaysClamp);
			}
		}
		if ((i.source.empty() && i.templateSource.empty() && (i.kind == ContentKind::Model || i.kind == ContentKind::Box))
			|| i.behavior >= ContentBehavior::EvacuationMap)
		{
			ImGui::SeparatorText("Gameplay behavior");
			int behavior = static_cast<int>(i.behavior);
			if (ImGui::Combo("Attach behavior", &behavior, "None\0Hiding space\0Key pickup\0Door\0Passage\0Evacuation map\0Glass tile\0Breakable pot\0Cymbal toy\0Lure\0"))
			{
				i.behavior = static_cast<ContentBehavior>(behavior);
				if (!GetContentSoundEvent(i.behavior)) { i.sound = {}; }
				if (i.behavior == ContentBehavior::Lure) { i.keyID = 60000; }
				changed = true;
				e.editPoint = 0;
				if (i.behavior == ContentBehavior::Hiding)
				{
					i.collision = true;
					i.collisionOffset = {0, 100, 0};
					i.halfExtents = {160, 80, 120};
					i.entryPoint = {0, 0, -200};
					i.exitPoint = {0, 0, -230};
				}
				if (i.behavior == ContentBehavior::Door)
				{
					i.collision = true;
					i.collisionOffset = {0, 100, 0};
					i.halfExtents = {50, 100, 15};
					i.entryPoint = {0, 60, 0};
				}
				if (i.behavior == ContentBehavior::Key || i.behavior == ContentBehavior::Passage)
				{
					i.collision = false;
				}
			}
			if (i.behavior != ContentBehavior::None)
			{
				changed |= ImGui::DragFloat("Interaction range", &i.interactionRadius, 1, 1, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
				changed |= ImGui::DragFloat3("Entry / interaction point", &i.entryPoint.x, 1);
				ImGui::Combo("Move anchor", &e.editPoint, "Object\0Entry\0Hide\0Exit\0Collision center\0");
				if (e.editPoint)
				{
					e.gizmo = 0;
				}
			}
			if (i.behavior == ContentBehavior::Key)
			{
				changed |= ImGui::InputInt("Key ID", &i.keyID);
			}
			if (i.behavior == ContentBehavior::Door)
			{
				changed |= ImGui::InputInt("Required key ID (0 = none)", &i.requiredKeyID);
				changed |= ImGui::Checkbox("Initially locked", &i.initiallyLocked);
				changed |= ImGui::DragFloat3("Door open offset", &i.openOffset.x, 1);
				changed |= ImGui::DragFloat("Door open yaw", &i.openYaw, 0.5f, -360, 360);
				changed |= ImGui::DragFloat("Open seconds", &i.openSeconds, 0.05f, 0.05f, 60);
				ImGui::TextWrapped("Object origin is the rotation pivot. Align the mesh with Visual offset.");
			}
			if (i.behavior == ContentBehavior::Hiding)
			{
				changed |= ImGui::DragFloat3("Hidden position", &i.hidePoint.x, 1);
				changed |= ImGui::DragFloat3("Exit position", &i.exitPoint.x, 1);
				changed |= ImGui::Checkbox("Breakable after uses", &i.breakable);
				changed |= ImGui::InputInt("Safe chase uses", &i.hidingUses);
			}
			if (i.behavior == ContentBehavior::Passage)
			{
				changed |= ImGui::Combo("Passage type", &i.passageKind, "Ladder\0Crawl\0Hanging bar\0");
				changed |= ImGui::DragFloat3("Passage endpoint", &i.exitPoint.x, 1);
			}
			changed |= ImGui::DragFloat3("Collision center", &i.collisionOffset.x, 1);
			ImGui::SeparatorText("Reusable content prefab");
			ImGui::InputText("Prefab name", &e.prefabName);
			if (ImGui::Button("Save content prefab"))
			{
				std::string error;
				std::filesystem::path path;
				if (e.prefabName.empty() || e.prefabName == "." || e.prefabName == ".." || e.prefabName.size() > 100 || e.prefabName.find_first_of("/\\:*?\"<>|") != std::string::npos)
				{
					e.status = "Use a file name without path separators.";
				}
				else if (Paths::GetAbsolutePath("Game/Content/BabyDoll/ContentPrefabs/" + e.prefabName + ".content.json", path) && SaveContentPrefab(path, i, error))
				{
					e.assetPath = "Game/Content/BabyDoll/ContentPrefabs/" + e.prefabName + ".content.json";
					e.status = "Content prefab saved. Use Place content prefab or drag it from the refreshed browser.";
				}
				else
				{
					e.status = error;
				}
			}
		}
		if (i.kind == ContentKind::PointLight || i.kind == ContentKind::SpotLight)
		{
			ImGui::SeparatorText("Light");
			changed |= ImGui::ColorEdit3("Color", &i.color.x);
			changed |= ImGui::DragFloat("Intensity", &i.intensity, 0.01f, 0, 20, "%.2f", ImGuiSliderFlags_AlwaysClamp);
			changed |= ImGui::DragFloat("Range (cm)", &i.range, 5, 1, 30000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			if (i.kind == ContentKind::SpotLight)
			{
				changed |= ImGui::DragFloat("Cone half-angle", &i.cone, 0.5f, 0.1f, 90, "%.1f", ImGuiSliderFlags_AlwaysClamp);
			}
			if (i.kind == ContentKind::PointLight)
			{
				changed |= ImGui::Checkbox("Monster proximity", &i.proximity);
				changed |= ImGui::DragFloat("Dark radius", &i.darkRadius, 10, 50, 5000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
				changed |= ImGui::DragFloat("Flicker seconds", &i.flickerTime, 0.01f, 0.05f, 5, "%.2f", ImGuiSliderFlags_AlwaysClamp);
			}
		}
		if (i.kind == ContentKind::Sound || i.kind == ContentKind::Model)
		{
			ImGui::SeparatorText("Asset");
			changed |= ImGui::InputText("Path", &i.asset);
			if (ImGui::Button("Use browser selection"))
			{
				i.asset = e.assetPath;
				changed = true;
			}
		}
		if (i.kind == ContentKind::Sound)
		{
			changed |= ImGui::Checkbox("Loop", &i.looping);
			changed |= ImGui::SliderFloat("Volume", &i.volume, 0, 1);
			changed |= ImGui::DragFloat("Min distance", &i.minDistance, 5, 1, 99999, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			changed |= ImGui::DragFloat("Max distance", &i.maxDistance, 10, i.minDistance + 1, 100000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			if (ImGui::Button("Audition at editor camera"))
			{
				StopContentAudio();
				auto clip = AssetManager::Get().LoadAudioClip(i.asset);
				if (clip)
				{
					const auto r = Matrix4x4::CreateFromQuaternion(cameraView.rotation);
					gameAudio.SetListenerPose(cameraView.position, {r.m[2][0], r.m[2][1], r.m[2][2]}, {r.m[1][0], r.m[1][1], r.m[1][2]});
					e.sounds[i.id] = gameAudio.PlaySoundAtLocation(clip, i.transform.position, i.minDistance, {i.volume, 1, i.maxDistance, i.looping});
				}
				else
				{
					e.status = "Cannot load WAV: " + i.asset;
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Stop sound"))
			{
				StopContentAudio();
			}
		}
		if (i.kind == ContentKind::Checkpoint)
		{
			ImGui::SeparatorText("Checkpoint");
			changed |= ImGui::DragFloat3("Trigger half size", &i.halfExtents.x, 2, 1, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			changed |= ImGui::DragFloat3("Respawn local offset", &i.respawnOffset.x, 2);
			ImGui::TextWrapped("Marker rotation sets respawn facing. Blue box triggers once per run; cyan dot is the respawn position.");
		}
		if (i.kind == ContentKind::Exit)
		{
			changed |= ImGui::DragFloat3("Exit trigger half size (cm)", &i.halfExtents.x, 2, 1, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
		}
		if (i.kind == ContentKind::Patrol)
		{
			changed |= ImGui::InputInt("Route order", &i.order);
		}
		if (i.kind == ContentKind::Box || i.kind == ContentKind::Model || i.kind == ContentKind::Existing || i.kind == ContentKind::Obstacle)
		{
			if ((i.source.empty() && i.templateSource.empty()) || i.kind == ContentKind::Obstacle)
			{
				changed |= ImGui::Checkbox("Gameplay collision", &i.collision);
			}
			else
			{
				ImGui::TextUnformatted(i.collision ? "Collision follows this object." : "Decorative object / separate gameplay volume.");
			}
			if ((i.source.empty() && i.templateSource.empty()) || i.kind == ContentKind::Obstacle)
			{
				changed |= ImGui::DragFloat3("Collision half size", &i.halfExtents.x, 1, 0.1f, 10000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
			}
		}
		if (i.kind == ContentKind::Traversal)
		{
			changed |= ImGui::Combo("Traversal kind", &i.order, "Ladder\0Crawl\0Hanging bar\0");
			changed |= ImGui::DragFloat3("Endpoint offset", &i.respawnOffset.x, 2);
			changed |= ImGui::DragFloat("Interaction width", &i.range, 2, 1, 10000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
		}
		if (i.kind == ContentKind::Ground)
		{
			changed |= ImGui::DragFloat3("Region half size", &i.halfExtents.x, 1, 0.1f, 10000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
			changed |= ImGui::DragFloat("Height difference (cm)", &i.groundRise, 1, -10000, 10000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
			changed |= ImGui::InputInt("Steps (0 = slope)", &i.order);
			if (i.order > 0)
			{
				ImGui::TextWrapped("Stair treads: 20cm thick. Space below is passable when body height fits. Orange steps show the support/clearance shape.");
			}
		}
		if (changed)
		{
			if (!e.interactionBefore)
			{
				e.interactionBefore = before;
			}
			rebuild = true;
			StopContentAudio();
		}
	}
	else
	{
		ImGui::TextWrapped("Click to select. Shift+click adds, Ctrl+click removes. Add markers from the Hierarchy panel.");
	}
	ImGui::Separator();
	ImGui::BeginDisabled(e.Selected() == nullptr);
	if (ImGui::Button("Duplicate"))
	{
		requestDuplicate = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("Copy"))
	{
		requestCopy = true;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!e.clipboard);
	if (ImGui::Button("Paste"))
	{
		requestPaste = true;
	}
	ImGui::EndDisabled();
	ImGui::Separator();
	ImGui::RadioButton("Move", &e.gizmo, 0);
	ImGui::SameLine();
	ImGui::RadioButton("Rotate", &e.gizmo, 1);
	ImGui::SameLine();
	ImGui::RadioButton("Scale", &e.gizmo, 2);
	ImGui::DragFloat("Move grid (cm)", &e.snap, 1, 0, 1000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::TextDisabled("0 = free movement. Position fields allow exact values.");
	ImGui::Checkbox("Show move grid", &e.showMoveGrid);
	ImGui::End();
	if (requestCopy)
	{
		copySelection();
	}
	if (requestDuplicate)
	{
		duplicate();
	}
	if (requestPaste)
	{
		paste();
	}
	const auto mouse = ImGui::GetMousePos();
	const bool overScene = mouse.x > origin.x + left && mouse.x < origin.x + size.x - right && mouse.y > origin.y + top && mouse.y < origin.y + size.y && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
	e.cameraControl = (overScene || e.cameraControl) && ImGui::IsMouseDown(ImGuiMouseButton_Right);
	if (!ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() && !e.cameraControl)
	{
		const bool ctrl = ImGui::GetIO().KeyCtrl;
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S))
		{
			save();
		}
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z))
		{
			undo();
		}
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y))
		{
			redo();
		}
		if (ImGui::IsKeyPressed(ImGuiKey_Delete))
		{
			remove();
		}
		if (overScene && !ctrl)
		{
			if (ImGui::IsKeyPressed(ImGuiKey_W))
			{
				e.gizmo = 0;
			}
			if (ImGui::IsKeyPressed(ImGuiKey_E))
			{
				e.gizmo = 1;
			}
			if (ImGui::IsKeyPressed(ImGuiKey_R))
			{
				e.gizmo = 2;
			}
			if (ImGui::IsKeyPressed(ImGuiKey_F) && e.Selected())
			{
				focus(*e.Selected());
			}
		}
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C))
		{
			copySelection();
		}
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V))
		{
			paste();
		}
		if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D))
		{
			duplicate();
		}
	}

	if (rebuild)
	{
		RebuildContentPreview();
	}
	// Drop assets onto the ground plane under the cursor.
	ImGui::SetNextWindowPos(ImVec2(origin.x + left, origin.y + top));
	ImGui::SetNextWindowSize(ImVec2(size.x - left - right, size.y - top));
	ImGui::Begin("Scene drop surface", nullptr, fixed | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::Dummy(ImGui::GetContentRegionAvail());
	if (ImGui::BeginDragDropTarget())
	{
		if (const auto* payload = ImGui::AcceptDragDropPayload("BABYDOLL_ASSET"))
		{
			const std::string path(static_cast<const char*>(payload->Data));
			ContentItem i;
			i.id = NextID(e.document);
			i.asset = path;
			i.name = std::filesystem::path(path).stem().string();
			i.kind = path.ends_with(".wav") ? ContentKind::Sound : ContentKind::Model;
			bool validDrop = true;
			if (path.ends_with(".content.json"))
			{
				const auto disk = Paths::FindDiskPath(path);
				std::string error;
				validDrop = disk && LoadContentPrefab(*disk, i, error);
				if (validDrop)
				{
					i.id = NextID(e.document);
				}
				else
				{
					e.status = error;
				}
			}
			const auto rot = Matrix4x4::CreateFromQuaternion(cameraView.rotation);
			const float tan = std::tan(cameraView.verticalFovDegrees * 3.14159265f / 360);
			const auto dir = rot.TransformPoint({((mouse.x - origin.x) / size.x * 2 - 1) * tan * size.x / size.y, (1 - (mouse.y - origin.y) / size.y * 2) * tan, 1}).Normalized();
			const float t = std::abs(dir.y) > 0.001f ? -cameraView.position.y / dir.y : 500;
			i.transform.position = cameraView.position + dir * (t > 0 ? t : 500);
			const auto before = e.document;
			if (validDrop)
			{
				e.Select(i.id);
				e.document.items.push_back(i);
				commit(before);
				RebuildContentPreview();
			}
		}
		ImGui::EndDragDropTarget();
	}
	// Draw authoring helpers in screen space. The renderer and shaders are untouched.
	auto* draw = ImGui::GetBackgroundDrawList();
	draw->PushClipRect(ImVec2(origin.x + left, origin.y + top), ImVec2(origin.x + size.x - right, origin.y + size.y), true);
	if (const ContentItem* selected = e.Selected(); selected && ContentPlacementEnabled(e, *selected) && e.gizmo == 0 && e.snap > 0 && e.showMoveGrid)
	{
		const Vector3 position = ContentWorldTransform(e, *selected).position;
		const float x = std::floor(position.x / e.snap) * e.snap;
		const float z = std::floor(position.z / e.snap) * e.snap;
		const float extent = e.snap * 10;
		const ImU32 color = IM_COL32(140, 165, 185, 65);
		const auto line = [&](const Vector3& a, const Vector3& b)
		{
			const auto start = screen.Project(a), end = screen.Project(b);
			if (start && end)
			{
				draw->AddLine(*start, *end, color);
			}
		};
		for (int n = -10; n <= 10; ++n)
		{
			line({x + n * e.snap, position.y, z - extent}, {x + n * e.snap, position.y, z + extent});
			line({x - extent, position.y, z + n * e.snap}, {x + extent, position.y, z + n * e.snap});
		}
	}
	std::string clicked;
	float iconDistance = 18.0f * 18.0f;
	for (const auto& i : e.document.items)
	{
		if (!ContentPlacementEnabled(e, i))
		{
			continue;
		}
		const bool selected = e.IsSelected(i.id);
		const Transform worldTransform = ContentWorldTransform(e, i);
		const auto tint = Color(i);
		if (e.showBounds && selected)
		{
			if (IsContentKey(i))
			{
				screen.Ring(*draw, worldTransform.position - Vector3{0, 100, 0}, i.source == "Silver key#0" ? 150.0f : layout.interactionDistance, tint);
			}
			else if (i.kind == ContentKind::PointLight || i.kind == ContentKind::SpotLight)
			{
				screen.Ring(*draw, worldTransform.position, i.range, tint);
			}
			else if (i.kind == ContentKind::Ground && i.order > 0)
			{
				const float depth = 2 * i.halfExtents.z / i.order;
				for (int step = 0; step < i.order; ++step)
				{
					const float top = i.groundRise * (step + 1) / i.order;
					const float z = -i.halfExtents.z + depth * (step + 0.5f);
					screen.Box(*draw, Matrix4x4::CreateTranslation({0, top - GroundPatch::StairTreadThickness * 0.5f, z}) * worldTransform.ToMatrix(), {i.halfExtents.x, GroundPatch::StairTreadThickness * 0.5f, depth * 0.5f}, IM_COL32(255, 160, 70, 210));
				}
			}
			else if (i.kind == ContentKind::Traversal)
			{
				const auto endpoint = screen.Project(worldTransform.position + i.respawnOffset);
				const auto start = screen.Project(worldTransform.position);
				if (start && endpoint)
				{
					draw->AddLine(*start, *endpoint, tint, 3);
				}
				screen.Ring(*draw, worldTransform.position, i.range * 0.5f, tint);
			}
			else if (i.kind == ContentKind::Sound)
			{
				screen.Ring(*draw, worldTransform.position, i.maxDistance, tint);
				screen.Ring(*draw, worldTransform.position, i.minDistance, IM_COL32(120, 255, 180, 180));
			}
			else if (i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart)
			{
				const float halfHeight = i.kind == ContentKind::MonsterStart ? 148.0f : 60.0f, radius = i.kind == ContentKind::MonsterStart ? 72.0f : 30.0f;
				screen.Box(*draw, Matrix4x4::CreateTranslation({0, halfHeight, 0}) * worldTransform.ToMatrix(), {radius, halfHeight, radius}, tint);
			}
			else
			{
				screen.Box(*draw, worldTransform.ToMatrix(), i.halfExtents, tint);
			}
			if (auto b = e.bases.find(i.templateSource.empty() ? i.source : i.templateSource); b != e.bases.end())
			{
				for (const auto& ob : b->second.obstacles)
				{
					screen.GameplayBox(*draw, worldTransform.ToMatrix(), ob.minimum, ob.maximum, IM_COL32(255, 160, 70, 210));
				}
			}
			if (i.source.empty() && i.templateSource.empty() && i.collision)
			{
				screen.GameplayBox(*draw, worldTransform.ToMatrix(), i.collisionOffset - i.halfExtents, i.collisionOffset + i.halfExtents, IM_COL32(255, 160, 70, 210));
			}
		}
		if (selected && i.behavior != ContentBehavior::None)
		{
			const auto point = [&](const Vector3& local, const char* name)
			{const auto p=screen.Project(worldTransform.ToMatrix().TransformPoint(local));if(p){draw->AddCircleFilled(*p,6,IM_COL32(100,255,180,255));draw->AddText(ImVec2(p->x+8,p->y),IM_COL32(100,255,180,255),name);} };
			point(i.entryPoint, "Entry");
			if (i.behavior == ContentBehavior::Hiding)
			{
				point(i.hidePoint, "Hide");
			}
			if (i.behavior == ContentBehavior::Hiding || i.behavior == ContentBehavior::Passage)
			{
				point(i.exitPoint, "Exit");
				const auto a = screen.Project(worldTransform.ToMatrix().TransformPoint(i.entryPoint)), b = screen.Project(worldTransform.ToMatrix().TransformPoint(i.exitPoint));
				if (a && b)
				{
					draw->AddLine(*a, *b, IM_COL32(100, 255, 180, 180), 2);
				}
			}
			if (e.showBounds)
			{
				screen.Ring(*draw, worldTransform.ToMatrix().TransformPoint(i.entryPoint), i.interactionRadius, tint);
			}
		}
		if (i.kind == ContentKind::Checkpoint && e.showBounds && selected)
		{
			const auto p = screen.Project(worldTransform.ToMatrix().TransformPoint(i.respawnOffset));
			if (p)
			{
				draw->AddCircleFilled(*p, 5, IM_COL32(100, 255, 255, 255));
				draw->AddText(ImVec2(p->x + 7, p->y + 7), tint, "respawn");
			}
		}
		if (!e.showIcons)
		{
			continue;
		}
		const auto p = screen.Project(worldTransform.position);
		if (!p)
		{
			continue;
		}
		draw->AddCircleFilled(*p, selected ? 13.0f : 10.0f, IM_COL32(18, 24, 32, 240));
		draw->AddCircle(*p, selected ? 13.0f : 10.0f, tint, 16, selected ? 3.0f : 1.5f);
		draw->AddText(ImVec2(p->x - 4, p->y - 7), tint, Icon(i));
		if (selected || i.kind == ContentKind::Patrol)
		{
			draw->AddText(ImVec2(p->x + 15, p->y - 8), tint, (i.kind == ContentKind::Patrol ? std::to_string(i.order) + " " + i.name : i.name).c_str());
		}
		const float d = (mouse.x - p->x) * (mouse.x - p->x) + (mouse.y - p->y) * (mouse.y - p->y);
		if (d < iconDistance)
		{
			iconDistance = d;
			clicked = i.id;
		}
		if (e.showBounds && selected && (i.kind == ContentKind::PlayerStart || i.kind == ContentKind::MonsterStart || i.kind == ContentKind::Checkpoint))
		{
			auto end = screen.Project(worldTransform.ToMatrix().TransformPoint({0, 0, 150}));
			if (end)
			{
				draw->AddLine(*p, *end, tint, 3);
			}
		}
	}
	std::vector<const ContentItem*> route;
	for (const auto& i : e.document.items)
	{
		if (i.enabled && i.kind == ContentKind::Patrol)
		{
			route.push_back(&i);
		}
	}
	std::stable_sort(route.begin(), route.end(), [](auto* a, auto* b)
					 { return a->order < b->order; });
	if (e.showBounds && route.size() > 1)
	{
		for (std::size_t n = 0; n < route.size(); ++n)
		{
			if (!e.IsSelected(route[n]->id) && !e.IsSelected(route[(n + 1) % route.size()]->id))
			{
				continue;
			}
			auto a = screen.Project(route[n]->transform.position), b = screen.Project(route[(n + 1) % route.size()]->transform.position);
			if (a && b)
			{
				draw->AddLine(*a, *b, IM_COL32(220, 130, 230, 150), 2);
			}
		}
	}
	draw->PopClipRect();
	bool usingGizmo = false;
	if (auto* i = e.Selected(); i && ContentPlacementEnabled(e, *i))
	{
		ImDrawList* gizmoDraw = ImGui::GetWindowDrawList();
		gizmoDraw->PushClipRect(ImVec2(origin.x + left, origin.y + top), ImVec2(origin.x + size.x - right, origin.y + size.y), true);
		ImGuizmo::SetDrawlist(gizmoDraw);
		ImGuizmo::SetRect(origin.x, origin.y, size.x, size.y);
		ImGuizmo::SetOrthographic(false);
		const bool table = ((i->templateSource.empty() ? i->source : i->templateSource).starts_with("Hide table#") || IsContentKey(*i) || IsContentDoor(*i) || (IsContentExit(*i) && i->kind != ContentKind::Exit) || i->kind == ContentKind::Traversal), start = i->kind == ContentKind::PlayerStart || i->kind == ContentKind::MonsterStart;
		const bool gate = IsContentDoor(*i);
		const bool locked = (e.gizmo != 0 && e.SelectionSnapshot().size() > 1) ||
			(e.gizmo != 0 && table && !(gate && e.gizmo == 1)) ||
			(e.gizmo == 1 && i->kind == ContentKind::Ground) || (e.gizmo == 2 && start);
		ImGuizmo::Enable(!locked && !e.cameraControl && !ImGui::GetIO().KeyShift && !ImGui::GetIO().KeyCtrl && (overScene || ImGuizmo::IsUsing()));
		const Transform selectedTransform = ContentWorldTransform(e, *i);
		auto matrix = selectedTransform.ToMatrix();
		Vector3* anchor = nullptr;
		if (e.SelectionSnapshot().size() == 1 && i->behavior != ContentBehavior::None && e.editPoint != 0)
		{
			anchor = e.editPoint == 1 ? &i->entryPoint : e.editPoint == 2 ? &i->hidePoint
													 : e.editPoint == 3	  ? &i->exitPoint
																		  : &i->collisionOffset;
			matrix = Matrix4x4::CreateTranslation(selectedTransform.ToMatrix().TransformPoint(*anchor));
		}
		float snap[3]{e.snap, e.snap, e.snap};
		const auto operation = e.gizmo == 0 ? ImGuizmo::TRANSLATE : e.gizmo == 1 ? (start || gate ? ImGuizmo::ROTATE_Y : ImGuizmo::ROTATE)
																				 : ImGuizmo::SCALE;
		const auto before = e.document;
		if (ImGuizmo::Manipulate(&screen.view.m[0][0], &screen.projection.m[0][0], operation, e.gizmo == 2 ? ImGuizmo::LOCAL : ImGuizmo::WORLD, &matrix.m[0][0], nullptr, e.gizmo == 0 && e.snap > 0 ? snap : nullptr))
		{
			if (!e.interactionBefore)
			{
				e.interactionBefore = before;
			}
			auto transformed = Transform::CreateFromMatrix(matrix);
			transformed.scale = {(std::max)(0.001f, transformed.scale.x), (std::max)(0.001f, transformed.scale.y), (std::max)(0.001f, transformed.scale.z)};
			if (e.gizmo == 0)
			{
				if (anchor)
				{
					Matrix4x4 inverse;
					if (selectedTransform.ToMatrix().GetAffineInverse(inverse))
					{
						*anchor = inverse.TransformPoint(transformed.position);
					}
					rebuild = true;
				}
				else
				{
					e.MoveSelection(transformed.position - ContentWorldTransform(e, *i).position);
				}
			}
			else if (e.gizmo == 1)
			{
				i->transform.rotation = gate
					? Quaternion::CreateFromEulerAngles({0, transformed.rotation.ToEulerAngles().yaw, 0})
					: transformed.rotation;
			}
			else
			{
				i->transform.scale = transformed.scale;
			}
			if (auto proxy = e.proxies.find(i->id); proxy != e.proxies.end())
			{
				if (auto* o = e.preview->FindGameObject(proxy->second))
				{
					o->GetComponent<TransformComponent>()->SetTransform(ContentWorldTransform(e, *i));
					for (const ContentItem& related : e.document.items)
					{
						if (auto child = e.proxies.find(related.id); child != e.proxies.end())
						{
							if (GameObject* member = e.preview->FindGameObject(child->second))
							{
								member->GetComponent<TransformComponent>()->SetTransform(ContentWorldTransform(e, related));
							}
						}
					}
				}
			}
		}
		usingGizmo = ImGuizmo::IsUsing() || ImGuizmo::IsOver();
		gizmoDraw->PopClipRect();
	}
	if (overScene && ImGui::IsMouseClicked(0) && (!usingGizmo || ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl) && !e.cameraControl)
	{
		if (!clicked.empty())
		{
			e.Select(clicked, ImGui::GetIO().KeyShift, ImGui::GetIO().KeyCtrl);
		}
		else
		{
			const auto rot = Matrix4x4::CreateFromQuaternion(cameraView.rotation);
			const float x = (mouse.x - origin.x) / size.x * 2 - 1, y = 1 - (mouse.y - origin.y) / size.y * 2, tan = std::tan(cameraView.verticalFovDegrees * 3.14159265f / 360);
			const auto dir = (rot.TransformPoint({x * tan * size.x / size.y, y * tan, 1})).Normalized();
			float nearest = 1e9f;
			std::string pick;
			for (const auto& [id, objectID] : e.proxies)
			{
				if (auto* root = e.preview->FindGameObject(objectID))
				{
					std::vector<GameObject*> nodes{root};
					for (std::size_t n = 0; n < nodes.size(); ++n)
					{
						auto* node = nodes[n];
						const auto& children = node->GetChildren();
						nodes.insert(nodes.end(), children.begin(), children.end());
						auto* c = node->GetComponent<StaticMeshComponent>();
						if (!c || !c->GetStaticMesh())
						{
							continue;
						}
						const auto& mesh = *c->GetStaticMesh();
						const auto matrix = node->GetComponent<TransformComponent>()->GetWorldMatrix();
						for (std::size_t k = 0; k + 2 < mesh.indices.size(); k += 3)
						{
							float d;
							const auto a = matrix.TransformPoint(mesh.vertices[mesh.indices[k]].position), b = matrix.TransformPoint(mesh.vertices[mesh.indices[k + 1]].position), cpoint = matrix.TransformPoint(mesh.vertices[mesh.indices[k + 2]].position);
							if (Triangle(cameraView.position, dir, a, b, cpoint, d) && d < nearest)
							{
								nearest = d;
								pick = id;
							}
						}
					}
				}
			}
			e.Select(pick, ImGui::GetIO().KeyShift, ImGui::GetIO().KeyCtrl);
		}
	}
	ImGui::End();
	if (e.interactionBefore && !ImGuizmo::IsUsing() && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(0))
	{
		e.history.Commit(*e.interactionBefore, e.document);
		e.interactionBefore.reset();
	}
}
