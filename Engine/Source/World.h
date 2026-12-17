#pragma once

#include "Audio/SoundGroupID.h"
#include "ComponentTypeIndex.h"
#include "CursorMode.h"
#include "Input/InputDispatcher.h"
#include "Input/InputState.h"
#include "ObjectID.h"
#include "Physics/JoltPhysicsScene.h"
#include "TickGroup.h"
#include "UI/WidgetLayer.h"
#include "UI/WorldWidgetScreenLayer.h"
#include "WeakObjectPtr.h"

#include <array>
#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

class AudioListenerComponent;
class AudioSystem;
class CameraComponent;
class Component;
class GameObject;
class RenderScene;
struct TickFunction;
struct Transform;

struct GameObjectDestroyingSubscription
{
	std::uint64_t id;
	std::function<void(const GameObject&)> callback;
};

struct GuiSubscription
{
	std::uint64_t id;
	std::function<void()> callback;
};

/** World가 무엇에 쓰이는지다. 만들 때 정하고 바뀌지 않는다. */
enum class WorldType : unsigned char
{
	// 게임 실행에서 플레이하는 World다.
	Game,
	// 에디터가 편집하는 World다. 플레이하지 않는다.
	Editor,
	// 에디터 Play가 편집 World를 복사해 플레이하는 World다.
	PlayInEditor,
	// 객체를 만들어 읽기만 하는 임시 World다(프리팹 만들기, UI 미리보기). 편집도 플레이도 하지 않는다.
	Inactive,
};

/** World::OpenLevel로 남긴 맵 열기 요청이다. */
struct LevelOpenRequest
{
	// 프로젝트 기준 상대 경로다. 예: Game/Content/Maps/A.level.json
	std::string levelPath;
	// 요청한 게임 코드가 정하는 값이다. 엔진은 해석하지 않고 새 World에 그대로 넘긴다.
	std::string options;
};

struct OpenLevelFailedSubscription
{
	std::uint64_t id;
	std::function<void(const LevelOpenRequest&)> callback;
};

/** 메인 스레드에서 사용하며 등록한 게임 객체를 단독 소유한다. */
class World
{
	// 생성과 소멸
public:
	/** 렌더 씬과 물리 씬을 생성한다. JoltRuntime 초기화 후 생성하고 런타임 종료 전에 소멸해야 한다. type은 World 수명 동안 바뀌지 않는다. */
	explicit World(WorldType type);
	~World();

	World(const World&) = delete;
	World& operator=(const World&) = delete;
	World(World&&) = delete;
	World& operator=(World&&) = delete;

	WorldType GetWorldType() const { return worldType; }
	/** 에디터가 편집하는 World인지다. 플레이 중인 World와 임시 World는 false다. */
	bool IsEditorWorld() const { return worldType == WorldType::Editor; }
	/** 에디터 Play로 플레이하는 World인지다. 게임 실행의 World는 false다. */
	bool IsPlayInEditor() const { return worldType == WorldType::PlayInEditor; }

private:
	WorldType worldType;

	// 입력
public:
	/** 이 월드의 입력 전달자를 빌려준다. 월드 수명 동안 유효하다. */
	InputDispatcher& GetInputDispatcher();

	/** 이 World의 게임 코드가 읽는 이번 프레임의 입력이다. 엔진이 프레임마다 채운다. 월드 수명 동안 유효하다. */
	const InputState& GetInput() const { return input; }

	/** 엔진이 이번 프레임의 입력을 건넨다. 게임 코드에서 호출하지 않는다. */
	void SetInput(const InputState& newInput) { input = newInput; }

	/**
	 * 엔진이 이번 프레임에 입력을 건네지 않을 때 호출한다. 누르던 키마다 뗌 이벤트를 만들고 마우스 입력을 비운다.
	 * 위젯이 가진 마우스 버튼과 hover도 끝낸다.
	 */
	void ReleaseInput();

	/** 이 World의 게임 코드가 바라는 커서 상태다. 적용 여부는 이 World를 보여 주는 뷰포트가 정한다. 기본은 Visible이다. */
	void SetCursorMode(CursorMode mode) { cursorMode = mode; }
	CursorMode GetCursorMode() const { return cursorMode; }

private:
	// gameObjects보다 먼저 선언해 더 늦게 파괴한다. 소멸하는 InputComponent가 전달자에서 자신을 제거할 수 있게 하기 위해서다.
	InputDispatcher inputDispatcher;
	// 엔진이 건넨 입력의 사본이다. 건네받기 전에는 아무 키도 눌리지 않은 상태다.
	InputState input;
	CursorMode cursorMode = CursorMode::Visible;

	// 렌더
public:
	/** 이 월드의 렌더 씬을 빌려준다. 월드 수명 동안 유효하다. */
	RenderScene& GetRenderScene();

private:
	// gameObjects보다 먼저 선언해 더 늦게 파괴한다. 이후 소멸하는 렌더 컴포넌트가 자신을 해제할 수 있게 하기 위해서다.
	std::unique_ptr<RenderScene> renderScene;

	// 물리
public:
	/** 이 월드의 물리 씬을 빌려준다. 월드 수명 동안 유효하다. */
	JoltPhysicsScene& GetPhysicsScene();

private:
	// 충돌 컴포넌트가 소멸 중에도 바디를 해제할 수 있도록 gameObjects보다 먼저 선언한다.
	JoltPhysicsScene physicsScene;

	// 오디오
public:
	/**
	 * 이 월드의 컴포넌트가 쓸 AudioSystem을 지정하고 이 월드의 소리 묶음을 새로 받는다. 비소유이며 nullptr는 해제다.
	 * 이전 AudioSystem의 묶음 재생은 모두 정리된다. 대상은 월드보다 오래 살아야 한다. BeginPlay 전에 부른다. 엔진 칸에 넣은 World는 엔진이 연결한다.
	 */
	void SetAudioSystem(AudioSystem* newAudioSystem);

	/** 지정한 AudioSystem을 빌려준다. 지정하지 않았으면 nullptr이다. */
	AudioSystem* GetAudioSystem() { return audioSystem; }
	const AudioSystem* GetAudioSystem() const { return audioSystem; }

	/** 이 월드의 소리 묶음이다. 컴포넌트는 이 묶음으로 재생한다. AudioSystem이 없으면 묶음 없음이다. */
	SoundGroupID GetSoundGroup() const { return soundGroup; }

private:
	AudioSystem* audioSystem = nullptr;
	// audioSystem에서 받은 이 월드의 묶음이다. 월드가 파괴되거나 AudioSystem이 바뀔 때 돌려준다.
	SoundGroupID soundGroup;

	// 카메라
public:
	/**
	 * 요청이 없을 때 쓸 기본 카메라를 정한다. 레벨에 저장되는 카메라다. nullptr는 해제다.
	 * 부착 전이거나 다른 월드, 미등록 객체의 카메라면 기존 값을 유지하고 false를 반환한다.
	 */
	bool SetDefaultCamera(CameraComponent* camera);
	/** 기본 카메라를 빌려준다. 정하지 않았거나 정한 카메라가 소멸했으면 nullptr이다. */
	CameraComponent* GetDefaultCamera() { return defaultCamera; }
	const CameraComponent* GetDefaultCamera() const { return defaultCamera; }

	/**
	 * owner가 camera로 화면을 보겠다고 요청한다. 나중에 넣은 요청이 먼저 쓰인다. 저장하지 않는다.
	 * 같은 owner가 여러 번 넣을 수 있고 RemoveCameras로 모두 뺀다. 넣은 쪽은 끝날 때 반드시 뺀다.
	 * camera 조건은 SetDefaultCamera와 같고, 어기거나 nullptr면 넣지 않고 false를 반환한다.
	 */
	bool PushCamera(const void* owner, CameraComponent* camera);
	/** owner가 넣은 요청을 모두 뺀다. 없으면 아무것도 하지 않는다. */
	void RemoveCameras(const void* owner);

	/**
	 * 화면에 쓰는 카메라를 빌려준다. 카메라가 지워지지 않은 가장 최근 요청의 카메라이고, 없으면 기본 카메라다.
	 * 둘 다 없으면 nullptr이다. 객체가 꺼져 있어도 반환한다. 게임 뷰포트는 꺼진 객체의 카메라로 그리지 않는다.
	 */
	CameraComponent* GetActiveCamera();
	const CameraComponent* GetActiveCamera() const;

	/**
	 * PushCamera로 넣은 요청의 카메라가 화면에 쓰이면 true다. 기본 카메라를 쓰면 false다.
	 * 지금은 시퀀스 카메라 컷만 요청을 넣으므로 게임은 이 값으로 컷신 중인지 판단한다.
	 * HUD가 보여야 하는 다른 요청이 생기면 요청에 용도를 표시해 나눈다.
	 */
	bool IsRequestedCameraActive() const;

private:
	/** camera가 이 월드에 등록된 객체에 붙어 있으면 true다. */
	bool IsCameraInThisWorld(const CameraComponent& camera) const;

	/** 화면 카메라 요청 하나다. owner는 비교에만 쓰며 가리키는 대상을 읽지 않는다. */
	struct CameraRequest
	{
		const void* owner = nullptr;
		WeakObjectPtr<CameraComponent> camera;
	};

	// 비소유. gameObjects보다 먼저 선언해 더 늦게 파괴한다. 소멸하는 CameraComponent가 지정을 해제할 수 있게 하기 위해서다.
	CameraComponent* defaultCamera = nullptr;
	// 넣은 순서다. 뒤쪽이 먼저 쓰인다. 지워진 카메라의 요청은 RemoveCameras로 빠질 때까지 남지만 건너뛴다.
	std::vector<CameraRequest> cameraRequests;

	// 청취자
public:
	/** 플레이를 시작한 청취자를 등록한다. AudioListenerComponent가 BeginPlay에서 부른다. 이미 있으면 무시한다. */
	void RegisterAudioListener(AudioListenerComponent* listener);

	/** 등록을 해제한다. AudioListenerComponent가 EndPlay에서 부른다. 없으면 무시한다. */
	void UnregisterAudioListener(AudioListenerComponent* listener);

	/** 등록 순서대로 소속 객체가 켜진 첫 청취자를 빌려준다. 없으면 nullptr이다. */
	const AudioListenerComponent* FindAudioListener() const;

private:
	// 비소유. 플레이 중인 청취자를 등록 순서대로 둔다. 여러 개면 FindAudioListener는 켜진 첫 번째를 쓴다.
	std::vector<AudioListenerComponent*> audioListeners;

	// Hierarchy 폴더
public:
	/** Hierarchy에서 만든 폴더의 경로 목록이다. /로 구분한다. 객체가 없어도 이 목록에 있으면 폴더가 보인다. */
	const std::vector<std::string>& GetFolderPaths() const { return folderPaths; }
	void SetFolderPaths(std::vector<std::string> newFolderPaths) { folderPaths = std::move(newFolderPaths); }

private:
	std::vector<std::string> folderPaths;

	// 객체 관리
public:
	/**
	 * 새 ObjectID를 발급해 등록하고 해당 객체가 삭제되기 전까지 유효한 비소유 포인터를 반환한다.
	 * 발급한 ID가 이 World의 기존 ID와 겹치면 다시 발급한다.
	 * 빈 입력, 소속 불일치, 이미 ID를 가진 객체, ID 발급 실패와 재발급 횟수 초과는 nullptr를 반환하고 입력 객체는 정리한다.
	 * Tick과 입력 콜백 안에서도 부를 수 있다. 할당 실패 예외는 전파한다.
	 * 플레이 중인 World에서는 등록 직후 BeginPlay를 부른다. 컴포넌트와 값은 등록 전에 채운다.
	 */
	GameObject* AddGameObject(std::unique_ptr<GameObject> newGameObject);

	/**
	 * 저장이나 복제에서 가져온 ID를 유지해 등록한다. 그 밖의 계약은 ID를 받지 않는 AddGameObject와 같다.
	 * 무효 ID, 이 World에 이미 있는 ID, 이미 ID를 가진 객체는 nullptr를 반환하고 입력 객체는 정리한다.
	 * 이미 있는 ID는 다시 발급하지 않고 거절한다.
	 * 삭제 예정 객체의 ID도 DestroyPendingGameObjects로 실제 삭제되기 전까지는 이미 있는 ID로 보고 거절한다.
	 */
	GameObject* AddGameObject(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID);

	/**
	 * AddGameObject(ID)처럼 등록하지만 생성 중으로 두고 BeginPlay를 넘기지 않는다. 실패 조건과 반환값도 같다.
	 * 호출자는 부모, 컴포넌트, 배치를 마친 뒤 같은 호출 흐름 안에서 맨 위 객체로 FinishSpawning을 부른다.
	 */
	GameObject* AddGameObjectDeferred(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID);

	/**
	 * root와 자손의 생성 중 표시를 끈다. 플레이 중이면 그중 켜진 객체에 부모부터 BeginPlay를 넘긴다.
	 * 등록되지 않은 객체면 아무것도 하지 않는다.
	 */
	void FinishSpawning(GameObject& root);

	/** 기본 GameObject에 이름과 Transform을 적용한 뒤 등록한다. name을 생략하면 객체 기본 이름을 유지한다. */
	[[nodiscard]] GameObject* CreateGameObject(const std::optional<std::string>& name, const Transform& transform);

	/**
	 * 등록된 객체와 그 자손을 삭제 예정으로 표시하고 대기 목록에 넣는다.
	 * 접수했거나 이미 대기 중이면 true를 반환한다.
	 * nullptr, 미등록 또는 삭제 처리 중이면 false를 반환한다.
	 */
	bool DestroyGameObject(GameObject* gameObject);

	/** 대기 객체에 알리고 등록 해제 후 파괴한다. 객체 목록이나 입력 바인딩 순회 중에는 호출하지 않는다. */
	void DestroyPendingGameObjects();

	/**
	 * World 안에서 유효한 구독 번호를 반환한다. 빈 콜백, 삭제 처리 중 또는 번호 소진 시 0을 반환한다.
	 * 계층을 정리하기 전에 대기 목록 순서대로 각 객체를 알린다. 등록된 구독자는 등록 순서대로 호출한다.
	 * 콜백은 참조를 보관하거나 예외를 밖으로 내보내지 않는다. World 자체의 소멸은 알리지 않는다.
	 */
	std::uint64_t SubscribeGameObjectDestroying(std::function<void(const GameObject&)> callback);

	/** 해제는 알림 중에도 즉시 적용한다. 0이나 이미 해제된 번호는 무시한다. */
	void UnsubscribeGameObjectDestroying(std::uint64_t subscriptionId);

	/**
	 * 이 World에 등록된 객체인지 확인한다. nullptr는 false다.
	 * nullptr이거나 살아 있는 객체만 받는다. 이미 파괴된 객체의 주소는 넘기지 않는다.
	 */
	bool ContainsGameObject(const GameObject* gameObject) const;

	/**
	 * 등록된 객체를 ID로 빌려준다. 없거나 삭제 예정이면 nullptr이다.
	 * 삭제 예정 객체는 찾지 못하지만 그 ID는 실제 삭제 전까지 복원 등록에 쓸 수 없다.
	 */
	GameObject* FindGameObject(const ObjectID& objectID);
	const GameObject* FindGameObject(const ObjectID& objectID) const;

	/**
	 * 삭제 예정 객체를 포함한 소유 목록을 등록 순서대로 빌려준다.
	 * 컨테이너 자체는 World 수명 동안 유효하다.
	 * 객체 추가나 실제 삭제 시 원소 참조와 반복자가 무효화될 수 있다.
	 * 객체 포인터는 해당 객체의 실제 파괴 전까지만 유효하다.
	 * const는 컨테이너에 적용되며 내부 GameObject는 수정할 수 있다.
	 * 순회 중 삭제 요청은 등록할 수 있지만 객체 등록이나 실제 삭제를 수행하지 않는다.
	 */
	const std::vector<std::unique_ptr<GameObject>>& GetGameObjects() const noexcept { return gameObjects; }

	/**
	 * 등록된 객체(삭제 예정 포함)에 붙은 T이거나 T의 파생 타입인 컴포넌트를 빌려준다. 순서는 정해져 있지 않다.
	 * 파생 타입은 TypeRegistry<Component>에 등록된 부모 관계로만 찾는다.
	 * 순회 중에는 이 World의 객체에 컴포넌트를 붙이거나 떼거나 객체를 실제로 등록, 삭제하지 않는다. 삭제 요청은 할 수 있다.
	 * const는 목록에 적용되며 컴포넌트는 수정할 수 있다.
	 */
	template <typename T>
		requires std::derived_from<T, Component>
	auto GetComponentsOfType() const
	{
		return componentTypeIndex.Find(std::type_index(typeid(T)))
			| std::views::transform([](Component* component) { return static_cast<T*>(component); });
	}

private:
	/** 검사한 뒤 목록과 ID 표에 넣기만 한다. 실패 조건과 반환값은 AddGameObject(ID)와 같다. BeginPlay는 넘기지 않는다. */
	GameObject* RegisterGameObject(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID);

	void NotifyGameObjectsDestroying() noexcept;

	// SetActive와 SetParent가 NotifyActiveChanged를 부르도록 허용한다.
	friend class GameObject;

private:
	// World가 소유 중인 삭제 대상의 주소를 빌린다. 실제 파괴 전에 목록을 비운다.
	std::vector<GameObject*> pendingDestroyGameObjects;
	std::vector<GameObjectDestroyingSubscription> destroyingSubscriptions;
	std::uint64_t nextDestroyingSubscriptionId = 1;
	bool isDestroyingPendingGameObjects = false;
	// gameObjects가 소유한 객체를 ID로 찾는 비소유 인덱스다. 삭제 예정 객체도 실제 파괴 직전까지 남아 있다.
	std::unordered_map<ObjectID, GameObject*> gameObjectsByID;
	// 등록된 객체의 컴포넌트를 타입별로 찾는 비소유 색인이다. gameObjectsByID와 같은 시점에 넣고 뺀다.
	// gameObjects보다 먼저 선언해 더 늦게 파괴한다. 객체가 소멸하는 동안 RemoveComponent가 색인을 건드릴 수 있어서다.
	ComponentTypeIndex componentTypeIndex;
	std::vector<std::unique_ptr<GameObject>> gameObjects;

	// UI
public:
	/** 이 World에 속한 최상위 위젯 층을 빌려준다. World와 함께 파괴되므로 이 World의 객체를 가리키는 위젯을 둔다. */
	WidgetLayer& GetWidgetLayer() { return widgetLayer; }

	/** 이 World의 WidgetComponent 위젯을 배치하는 층을 빌려준다. World와 함께 파괴된다. */
	WorldWidgetScreenLayer& GetWorldWidgetScreenLayer() { return worldWidgetScreenLayer; }

	/**
	 * 엔진의 GUI 단계에 부를 함수를 구독한다. 플레이를 시작한 World(일시정지 포함)에만 부르며 ImGui 창을 그려도 된다.
	 * GUI를 쓰는 앱이 그리는 프레임에만 부른다. 콜백에서 바꾼 World 상태는 다음 갱신에 반영된다. 콜백은 예외를 내보내지 않는다.
	 * World 안에서 유효한 구독 번호를 반환하며, 빈 콜백, 알림 중 또는 번호 소진 시 0을 반환한다.
	 */
	std::uint64_t SubscribeGui(std::function<void()> callback);

	/** 해제는 알림 중에도 즉시 적용한다. 0이나 이미 해제된 번호는 무시한다. */
	void UnsubscribeGui(std::uint64_t subscriptionId);

private:
	// GUI 단계에서 엔진만 부른다.
	friend class Engine;
	/** 구독을 등록 순서대로 부른다. */
	void DrawGui();

	// gameObjects보다 나중에 선언해 먼저 파괴한다. 위젯이 소멸하는 동안 가리키던 게임 객체가 남아 있게 하기 위해서다.
	WidgetLayer widgetLayer;
	// 비소유 목록이다. 컴포넌트는 EndPlay에서 빠지고 ~World가 객체 파괴 전에 EndPlay를 부르므로, 파괴될 때는 비어 있다.
	WorldWidgetScreenLayer worldWidgetScreenLayer;
	std::vector<GuiSubscription> guiSubscriptions;
	std::uint64_t nextGuiSubscriptionId = 1;
	// 알림 중 해제는 번호만 0으로 바꾸고 끝난 뒤 지운다.
	bool isDrawingGui = false;

	// 플레이 시작과 끝
public:
	/**
	 * 플레이를 시작한다. 지금 등록된 객체 중 계층에서 활성인 것이 등록 순서대로 BeginPlay를 받는다. 이미 시작했으면 아무것도 하지 않는다.
	 * 꺼진 객체는 플레이 중 처음 켜질 때 받는다. 생성 중인 객체는 FinishSpawning 때 받는다.
	 */
	void BeginPlay();

	/** BeginPlay를 받았으면 true다. 편집 중인 World는 계속 false다. */
	bool HasBegunPlay() const { return hasBegunPlay; }

	/**
	 * 플레이를 끝낸다. BeginPlay를 받았던 객체가 등록 순서대로 EndPlay를 받는다. 시작하지 않았으면 아무것도 하지 않는다.
	 * World가 파괴될 때도 호출되므로 직접 부르지 않아도 짝은 맞는다.
	 */
	void EndPlay();

private:
	void BeginPlayGameObject(GameObject& gameObject);
	void EndPlayGameObject(GameObject& gameObject);

	/**
	 * 활성 값이나 부모가 바뀐 gameObject를 알린다. GameObject::SetActive와 SetParent만 부른다.
	 * 플레이 중이면 gameObject와 자손 중 지금 켜졌고 아직 BeginPlay를 받지 않은 객체에 부모부터 BeginPlay를 넘긴다.
	 * 플레이 중에 꺼졌으면 gameObject와 자손의 AudioComponent 재생을 멈춘다.
	 */
	void NotifyActiveChanged(GameObject& gameObject);

	/** 플레이 중에 부른다. root와 자손 중 켜졌고 아직 BeginPlay를 받지 않은 객체에 부모부터 BeginPlay를 넘긴다. */
	void BeginPlaySubtree(GameObject& root);

private:
	bool hasBegunPlay = false;

	// 맵 열기 요청
public:
	/**
	 * 다음 프레임에 이 World가 든 엔진 칸을 levelPath 맵으로 바꾸도록 요청한다. 여러 번 부르면 마지막 요청만 남는다.
	 * 읽기에 실패하면 엔진이 로그를 남기고 이 World를 유지한 채 SubscribeOpenLevelFailed로 알린다. 엔진 칸에 들지 않은 World에서는 처리되지 않는다.
	 */
	void OpenLevel(std::string levelPath, std::string options = {});

	/** 이 World를 연 요청이다. 처음 실행이나 에디터 Play 시작처럼 요청 없이 만든 World면 nullptr다. World 수명 동안 유효하다. */
	const LevelOpenRequest* GetOpenRequest() const { return openedBy ? &*openedBy : nullptr; }

	/** 게임이 끝나기를 요청한다. 엔진이 다음 프레임에 이 World의 칸에서 처리한다(WorldContext::SetQuitGameHandler). */
	void RequestQuitGame() { quitGameRequested = true; }

	/**
	 * 엔진이 이 World의 OpenLevel 요청을 열지 못하면 그 요청으로 알린다. 이때 이 World는 그대로 남는다. 등록 순서대로 부른다.
	 * World 안에서 유효한 구독 번호를 반환하며, 빈 콜백, 알림 중 또는 번호 소진 시 0을 반환한다.
	 * 콜백은 요청을 보관하거나 예외를 밖으로 내보내지 않는다. 콜백에서 다시 OpenLevel을 부르면 다음 프레임에 처리된다.
	 */
	std::uint64_t SubscribeOpenLevelFailed(std::function<void(const LevelOpenRequest&)> callback);

	/** 해제는 알림 중에도 즉시 적용한다. 0이나 이미 해제된 번호는 무시한다. */
	void UnsubscribeOpenLevelFailed(std::uint64_t subscriptionId);

private:
	// 아래는 요청을 처리하는 엔진 칸만 부른다.
	friend class WorldContext;
	/** 남은 요청을 꺼내고 비운다. 없으면 nullopt다. */
	std::optional<LevelOpenRequest> TakePendingOpenRequest();
	/** 새로 읽은 World에 자신을 연 요청을 적는다. */
	void SetOpenRequest(LevelOpenRequest request) { openedBy = std::move(request); }
	/** 요청이 있었으면 true를 반환하고 비운다. */
	bool TakeQuitGameRequest() { return std::exchange(quitGameRequested, false); }
	/** 요청을 열지 못했을 때 구독을 등록 순서대로 부른다. */
	void NotifyOpenLevelFailed(const LevelOpenRequest& request);


	std::optional<LevelOpenRequest> pendingOpenRequest;
	std::optional<LevelOpenRequest> openedBy;
	bool quitGameRequested = false;
	std::vector<OpenLevelFailedSubscription> openLevelFailedSubscriptions;
	std::uint64_t nextOpenLevelFailedSubscriptionId = 1;
	// 알림 중 해제는 번호만 0으로 바꾸고 끝난 뒤 지운다.
	bool isNotifyingOpenLevelFailed = false;

	// 갱신
public:
	/**
	 * 한 프레임을 갱신한다. 입력 전달, PrePhysics Tick, 물리, PostPhysics Tick, 삭제 처리 순이다. deltaTime는 초 단위다.
	 * 엔진이 칸마다 프레임에 한 번 호출한다. deltaTime이 MaxDeltaTime보다 길면 MaxDeltaTime만큼만 진행한다.
	 */
	void Update(float deltaTime);

	/**
	 * currentTickGroup에 등록된 TickFunction을 실행한다. 같은 단계 안의 순서는 보장하지 않는다. deltaTime는 초 단위다.
	 * Tick 중에 등록된 것은 같은 프레임에 돌고, 해제된 것은 남은 차례에서 빠진다. 같은 World의 Tick을 다시 부르지 않는다.
	 */
	void Tick(float deltaTime, TickGroup currentTickGroup);

	/** PrePhysics, PostPhysics 순으로 이어서 갱신한다. 두 단계 사이에 물리 갱신을 두지 않는 호출자가 쓴다. */
	void Tick(float deltaTime);

	/** BeginPlay 흐름이 부른다. canEverTick이 false거나 이미 등록됐으면 아무것도 하지 않는다. 등록 중에는 tickGroup을 바꾸지 않는다. */
	void RegisterTickFunction(TickFunction& tickFunction);

	/** EndPlay 흐름이 부른다. 등록되지 않았으면 아무것도 하지 않는다. */
	void UnregisterTickFunction(TickFunction& tickFunction);

private:
	// 한 단계에서 Tick 중에 새로 등록된 것을 다시 도는 최대 횟수다. 넘으면 남은 것은 다음 프레임에 돈다.
	static constexpr int MaxTickWaves = 100;
	// 한 프레임에 게임 시간이 나아가는 최대 초. 로딩 같은 긴 멈춤 뒤 첫 프레임이 시퀀스, 애니메이션, 물리를 한꺼번에 건너뛰지 않게 한다.
	static constexpr float MaxDeltaTime = 0.4f;
	// 단계별 등록 목록이다. 번호는 TickGroup 값이다. 비소유이며 EndPlay가 파괴 전에 등록을 푼다.
	std::array<std::vector<TickFunction*>, TickGroupCount> tickFunctionsByGroup;
	// Tick이 목록을 도는 중이면 true다. 이때 해제는 자리만 nullptr로 바꾼다.
	bool isTicking = false;
};
