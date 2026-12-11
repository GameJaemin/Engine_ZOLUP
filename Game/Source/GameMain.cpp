#include "Engine.h"
#include "GameLaunch.h"
#include "BabyDoll/PlayerMoveComponent.h"

#include <sstream>
#include <cwchar>
#include <string>
#include <string_view>
#include <cstdio>
#include <filesystem>
#include <exception>
#include <functional>

int wmain(int argc, wchar_t* argv[])
{
	bool triggerAuthoringTest=false;
	bool widgetCaptureTest=false;
	bool bodyHeartVisualTest=false;
	bool stitchCreatureAnimationTest=false;
	bool heldItemInteractionTest=false;
	bool gameStartTest=false;
	bool editorTitleTest=false;
	bool scenarioArtSwap=false;
	bool hidingAuthoringTest=false;
	bool contentAuthoringTest=false;
	int playSpawnAudit=0;
	int contentKit=0;
	GameLaunch::ContentKitOptions contentKitOptions;
	bool resaveOnly=false;
	int prefabize=0;
	std::string renderMapDump;
	bool playerCharacterCapture=false;
	bool scenarioB1Review=false,scenarioGuide=false,scenarioReview=false,scenarioTest=false,scenarioNetTest=false,scenarioFlow=false,scenarioFirstFloor=false,scenarioEditTest=false,scenarioFloorsOnly=false,hideSmashReview=false,hideTableReview=false,stitchStuckTest=false;
	bool testPrototype = false, testPrototypeNet = false;
	bool runEditor = false;
	bool startFullscreen = true, windowTest=false;
	bool runThirdPerson = false;
	std::string reviewLevel;
	bool stockLevelReview = false;
	bool walkLevel=false,walkTest=false,walkCapture=false,editorPlayTest=false,walkModeTest=false;
	std::string walkPath="Game/Content/Maps/LV01_Exhibition.level.json";
	BabyDollOnlineLaunch onlineLaunch;
	for (int index = 1; index < argc; ++index)
	{
		const std::wstring_view argument(argv[index]);
		// Automated runs keep the first step deterministic (either foot); play uses the v5 random first foot.
		if (argument.ends_with(L"-test") || argument.starts_with(L"--net-autotest")) { PlayerMoveComponent::randomFirstFoot = false; }
		if (argument == L"--windowed") startFullscreen = false;
		if (argument == L"--trigger-authoring-test") triggerAuthoringTest=true;
		if (argument == L"--hiding-authoring-test") hidingAuthoringTest=true;
		if (argument == L"--content-authoring-test") contentAuthoringTest=true;
		if (argument == L"--play-spawn-audit") playSpawnAudit=1;
		if (argument == L"--play-spawn-strict") playSpawnAudit=2;
		if (argument == L"--bake-play-rigs") playSpawnAudit=3;
		if (argument == L"--export-content-prefabs") contentKit=1;
		if (argument == L"--component-map-test") contentKit=2;
		if (argument == L"--export-kit-variants") { contentKitOptions.variantsOnly = true; contentKit=1; }
		if (argument == L"--overview-map-test") contentKit=3;
		if (argument == L"--prefabize-1f") prefabize=1;
		if (argument == L"--prefabize-b1f") prefabize=2;
		if (argument == L"--spread-b1") prefabize=4;
		if (argument == L"--resave-map") { resaveOnly = true; prefabize=4; }
		if (argument == L"--view-power") contentKitOptions.viewPower = true;
		if (argument.starts_with(L"--view-at=")) { std::wstringstream list{std::wstring(argument.substr(10))}; std::wstring one; while (std::getline(list, one, L';')) { std::array<float,4> v{}; if (swscanf_s(one.c_str(), L"%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]) == 4) contentKitOptions.views.push_back(v); } }
		if (argument == L"--prefabize-rest") prefabize=3;
		if (argument.starts_with(L"--rendermap-dump=")) { const auto text=std::filesystem::path(argument.substr(17)).generic_u8string(); renderMapDump.assign(text.begin(),text.end()); }
		if (argument.starts_with(L"--crawl-capture=")) { int link = -1, back = 0; if (swscanf_s(std::wstring(argument.substr(16)).c_str(), L"%d,%d", &link, &back) >= 1) { contentKitOptions.crawlCapture = link; contentKitOptions.crawlReverse = back != 0; } }
		if (argument == L"--hide-camera-test") { contentKitOptions.hideCamera = true; contentKit=3; }
		if (argument.starts_with(L"--play-map-test=")) { const auto text=std::filesystem::path(argument.substr(16)).generic_u8string(); contentKitOptions.playMap.assign(text.begin(),text.end()); contentKit=3; }
		if (argument == L"--babydoll-window-test") windowTest = true;
		if (argument == L"--contents" || argument == L"--babydoll-editor" || argument == L"--export-prototype-map"
			|| argument == L"--babydoll-scene-test" || argument == L"--babydoll-gallery-export-test"
			|| argument == L"--babydoll-scene-transform-version" || argument == L"--babydoll-character-content-version")
		{
			std::fputs("The legacy contents scene and editor have been removed. Use --editor and Maps/Map_Prototype.\n", stderr);
			return 2;
		}
		if(argument==L"--player-character-capture")playerCharacterCapture=true;
		if(argument==L"--level-scenario-review")scenarioReview=true;
		if(argument==L"--hide-smash-review")hideSmashReview=true;
		if(argument==L"--hide-table-review")hideSmashReview=hideTableReview=true;
		if(argument==L"--stitch-stuck-test")stitchStuckTest=true;
		if(argument==L"--level-scenario-b1-review"){scenarioReview=true;scenarioB1Review=true;}
		if(argument==L"--level-scenario-guide-test")scenarioGuide=true;
		if(argument==L"--level-scenario-rules-test") return GameLaunch::RunScenarioRules();
		if(argument==L"--level-scenario-test")scenarioTest=true;
		if(argument==L"--level-scenario-floor-test"){scenarioTest=true;scenarioFloorsOnly=true;}
		if(argument==L"--uiux-v5-test")widgetCaptureTest=true;
		if(argument==L"--body-heart-visual-test"){bodyHeartVisualTest=true;startFullscreen=false;}
		if(argument==L"--stitch-creature-animation-test"){stitchCreatureAnimationTest=true;startFullscreen=false;}
		if(argument==L"--held-item-interaction-test"){heldItemInteractionTest=true;startFullscreen=false;}
		if(argument==L"--game-start-test"){gameStartTest=true;startFullscreen=false;}
		if(argument==L"--editor-title-test")editorTitleTest=true;
		if(argument==L"--level-scenario-flow-test")scenarioFlow=true;
		if(argument==L"--level-scenario-1f-test"){scenarioFlow=true;scenarioFirstFloor=true;}
		if(argument==L"--art-swap-flow-test"){scenarioFlow=true;scenarioArtSwap=true;}
		if(argument==L"--level-scenario-edit-test")scenarioEditTest=true;
		if(argument==L"--level-scenario-net-test")scenarioNetTest=true;
		if (argument == L"--prototype-map-test") { testPrototype = true; }
		if (argument == L"--prototype-map-net-test") { testPrototypeNet = true; }
		if (argument == L"--net-expect-reject") { onlineLaunch.expectReject = true; }
		if (argument == L"--net-test-mismatch") { onlineLaunch.mismatch = true; }
		if(argument==L"--lv01-play")walkLevel=true;
		if(argument==L"--lv01-walk-test"){walkLevel=true;walkTest=true;}
		if(argument==L"--lv01-capture"){walkLevel=true;walkTest=true;walkCapture=true;}
		if(argument==L"--lv01-editor-play-test")editorPlayTest=true;
		if(argument==L"--walk-mode-test")walkModeTest=true;
		constexpr std::wstring_view walkPrefix=L"--lv01-play=";
		if(argument.starts_with(walkPrefix)){const auto text=std::filesystem::path(argument.substr(walkPrefix.size())).generic_u8string();walkPath.assign(text.begin(),text.end());walkLevel=true;}
		constexpr std::wstring_view stockPrefix=L"--lv01-stock-verify=";
		if(argument.starts_with(stockPrefix))
		{
			const auto text=std::filesystem::path(argument.substr(stockPrefix.size())).generic_u8string();
			reviewLevel.assign(text.begin(),text.end());stockLevelReview=true;
		}
		constexpr std::wstring_view reviewPrefix=L"--lv01-verify=";
		if(argument.starts_with(reviewPrefix))
		{
			const auto text=std::filesystem::path(argument.substr(reviewPrefix.size())).generic_u8string();
			reviewLevel.assign(text.begin(),text.end());
		}
		// BabyDoll 온라인 협동: --net-host, --net-join=<IPv4>, --net-autotest[=초]
		if (argument == L"--net-host") { onlineLaunch.host = true; }
		if (argument.starts_with(L"--net-join"))
		{
			onlineLaunch.join = true;
			if (argument.size() > 11 && argument[10] == L'=')
			{
				const std::wstring_view address = argument.substr(11);
				onlineLaunch.address.assign(address.begin(), address.end());
			}
		}
		if (argument.starts_with(L"--net-autotest"))
		{
			onlineLaunch.autoTest = true;
			if (argument.size() > 15 && argument[14] == L'=') { onlineLaunch.autoTestSeconds = std::stof(std::wstring(argument.substr(15))); }
		}
		if (argument == L"--babydoll-audio-test")
		{
			return GameLaunch::RunAudioPreview();
		}
		if (argument == L"--babydoll-test")
		{
			return GameLaunch::RunPrototype();
		}
		if (argument == L"--third-person")
		{
			runThirdPerson = true;
		}
		if (argument == L"--third-person-test")
		{
			return GameLaunch::RunThirdPersonTests();
		}
		if (argument == L"--editor" || argument == L"--asset-editor")
		{
			runEditor = true;
		}
	}

	// 실행할 것을 먼저 고르고 Engine은 그 뒤에 만든다. 시작 창 모드를 Engine 생성자로 넘겨 창이 처음부터 그 모드로 보이게 하기 위해서다.
	// 분기는 위에서부터 먼저 맞는 하나만 고르며, 이 순서가 인자 조합의 우선순위다.
	WindowMode windowMode = WindowMode::Windowed;
	std::function<int(Engine&)> run;
	// 예외를 메시지로 출력하고 1을 돌려준다. 에디터와 3인칭 실행은 디버거가 예외 자리에서 멈추도록 감싸지 않는다.
	const auto guarded = [](auto body) {
		return [body](Engine& engine) {
			try { return body(engine); }
			catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
		};
	};
	if (editorTitleTest) { run = guarded([](Engine& e) { return GameLaunch::RunEditorTitle(e); }); }
	else if (gameStartTest) { run = guarded([&](Engine& e) { return GameLaunch::RunGameStart(e, onlineLaunch, true); }); }
	else if (widgetCaptureTest) { run = guarded([](Engine& e) { return GameLaunch::RunWidgetCapture(e); }); }
	else if (bodyHeartVisualTest) { run = guarded([](Engine& e) { return GameLaunch::RunBodyHeartVisualTests(e); }); }
	else if (stitchCreatureAnimationTest) { run = guarded([](Engine& e) { return GameLaunch::RunStitchCreatureAnimationTests(e); }); }
	else if (heldItemInteractionTest) { run = guarded([](Engine& e) { return GameLaunch::RunHeldItemInteractionTests(e); }); }
	else if (!renderMapDump.empty()) { run = guarded([&](Engine& e) { return GameLaunch::RunRenderMap1F(e, renderMapDump); }); }
	else if (prefabize == 4) { run = guarded([&](Engine& e) { return GameLaunch::RunSpreadBasement(e, resaveOnly); }); }
	else if (prefabize) { run = guarded([&](Engine& e) { return GameLaunch::RunPrefabize(e, prefabize); }); }
	else if (contentKit) { run = guarded([&](Engine& e) { return GameLaunch::RunContentKit(e, contentKit == 1, contentKit == 3, contentKitOptions); }); }
	else if (playSpawnAudit) { run = guarded([&](Engine& e) { return GameLaunch::RunPlaySpawnAudit(e, playSpawnAudit); }); }
	else if (contentAuthoringTest) { run = guarded([](Engine& e) { return GameLaunch::RunContentAuthoring(e); }); }
	else if (hidingAuthoringTest) { run = guarded([](Engine& e) { return GameLaunch::RunHidingAuthoring(e); }); }
	else if (triggerAuthoringTest) { run = guarded([](Engine& e) { return GameLaunch::RunTriggerAuthoring(e); }); }
	else if (windowTest) { run = guarded([](Engine& e) { return GameLaunch::RunWindowTests(e); }); }
	else if (scenarioGuide) { run = guarded([](Engine& e) { return GameLaunch::RunScenarioGuide(e); }); }
	else if (playerCharacterCapture) { run = guarded([](Engine& e) { return GameLaunch::RunPlayerCapture(e); }); }
	else if (stitchStuckTest) { run = guarded([&](Engine& e) { return GameLaunch::RunStitchStuckTest(e); }); }
	else if (hideSmashReview) { run = guarded([&](Engine& e) { return GameLaunch::RunHideSmashReview(e, hideTableReview); }); }
	else if (scenarioReview) { run = guarded([&](Engine& e) { return GameLaunch::RunScenarioReview(e, scenarioB1Review); }); }
	else if (scenarioEditTest) { run = guarded([](Engine& e) { return GameLaunch::RunScenarioEdit(e); }); }
	else if (scenarioFlow) { run = guarded([&](Engine& e) { return GameLaunch::RunScenarioFlow(e, scenarioFirstFloor, scenarioArtSwap); }); }
	else if (scenarioNetTest)
	{
		onlineLaunch.autoTest = true; onlineLaunch.v4Scenario = false;
		run = guarded([&](Engine& e) { return GameLaunch::RunPrototypeMap(e, onlineLaunch, true); });
	}
	else if (scenarioTest) { run = guarded([&](Engine& e) { return GameLaunch::RunScenario(e, scenarioFloorsOnly); }); }
	else if (testPrototypeNet)
	{
		onlineLaunch.autoTest = true; onlineLaunch.v4Scenario = !onlineLaunch.expectReject;
		if (onlineLaunch.autoTestSeconds == 45) { onlineLaunch.autoTestSeconds = 22; }
		run = guarded([&](Engine& e) { return GameLaunch::RunPrototypeMap(e, onlineLaunch); });
	}
	else if (testPrototype) { run = guarded([](Engine& e) { return GameLaunch::RunPrototypeMap(e); }); }
	else if (walkModeTest) { run = guarded([](Engine& e) { return GameLaunch::RunWalkModeTests(e); }); }
	else if (editorPlayTest) { run = guarded([](Engine& e) { return GameLaunch::RunEditorPlayTests(e); }); }
	else if (walkLevel) { run = guarded([&](Engine& e) { return GameLaunch::RunWalk(e, walkPath, walkTest, walkCapture); }); }
	else if (!reviewLevel.empty()) { run = guarded([&](Engine& e) { return GameLaunch::RunReview(e, reviewLevel); }); }
	else if (runEditor)
	{
		// 편집하려고 여는 실행이라 창 모드로 시작한다. 전체 화면은 F11로 켠다.
		run = [&](Engine& e) { return GameLaunch::RunEditor(e, onlineLaunch); };
	}
	else if (runThirdPerson) { run = [](Engine& e) { return GameLaunch::RunThirdPerson(e); }; }
	else if (!onlineLaunch.host && !onlineLaunch.join) { run = [&](Engine& e) { return GameLaunch::RunEditor(e, onlineLaunch); }; }
	else
	{
		// 전체 화면으로 시작하는 실행은 온라인 게임 시작 하나다. --windowed로 끈다.
		if (startFullscreen) { windowMode = WindowMode::WindowedFullscreen; }
		run = guarded([&](Engine& e) { return GameLaunch::RunGameStart(e, onlineLaunch); });
	}

	Engine engine(stockLevelReview ? nullptr : &GameLaunch::RegisterComponents, windowMode);
	return run(engine);
}
