#include "EditorApplication.h"
#include "Engine.h"
#include "GameApplication.h"
#include "ThirdPerson/ThirdPersonTests.h"
#include "BabyDoll/BabyDollApplication.h"
#include "BabyDoll/BabyDollOnline.h"
#include "BabyDoll/PrototypeTests.h"
#include "BabyDoll/LevelCharacterComponents.h"
#include "BabyDoll/LevelReviewApplication.h"
#include "BabyDoll/LevelWalkApplication.h"
#include "BabyDoll/LevelEditorApplication.h"
#include "BabyDoll/LevelEditorPlayTests.h"
#include "BabyDoll/WalkModeTests.h"
#include "BabyDoll/PrototypeMapComponent.h"
#include "BabyDoll/PrototypeMapTests.h"
#include "BabyDoll/LevelScenarioTests.h"
#include "BabyDoll/LevelScenarioFlowTests.h"
#include "BabyDoll/LevelScenarioEditTests.h"
#include "BabyDoll/LevelScenarioReviewTests.h"
#include "BabyDoll/PlayerCharacterCaptureTests.h"
#include "BabyDoll/LevelScenarioGuideTests.h"
#include "BabyDoll/GamePlayWindowTests.h"
#include "BabyDoll/TriggerAuthoringTests.h"
#include "BabyDoll/HidingAuthoringTests.h"
#include "BabyDoll/ContentAuthoringTests.h"
#include "BabyDoll/PlaySpawnAuditTests.h"
#include "BabyDoll/ContentKitTests.h"
#include "BabyDoll/PrefabizeLevel.h"
#include "BabyDoll/SpreadBasement.h"
#include <sstream>
#include <cwchar>
#include "BabyDoll/GameRig.h"
#include "BabyDoll/ObjectSoundAuthoring.h"
#include "BabyDoll/PatrolRouteAuthoring.h"
#include "BabyDoll/ThirdPersonCameraAuthoring.h"

#include <string>
#include <string_view>
#include <cstdio>
#include <filesystem>

namespace
{
	/** 게임 컴포넌트 타입을 모두 등록한다. 어떤 Application으로 실행하든 Engine이 호출한다. */
	bool RegisterGameComponentTypes(ComponentTypeRegistry& registry)
	{
		return RegisterPrototypeLightType() && GameRig::Register(registry) && ThirdPersonCameraAuthoring::Register(registry) && ObjectSoundAuthoring::Register(registry) && SoundAuthoring::Register(registry) && PatrolRouteAuthoring::Register(registry) && RegisterLevelCharacterComponents(registry) && RegisterLevelCollisionComponents(registry) && RegisterLevelPrototypePresentation(registry) && RegisterLevelEditorPlayComponent(registry) && RegisterPrototypeMapComponents(registry);
	}
}

int wmain(int argc, wchar_t* argv[])
{
	bool triggerAuthoringTest=false;
	bool scenarioArtSwap=false;
	bool hidingAuthoringTest=false;
	bool contentAuthoringTest=false;
	int playSpawnAudit=0;
	int contentKit=0;
	int prefabize=0;
	bool playerCharacterCapture=false;
	bool scenarioB1Review=false,scenarioGuide=false,scenarioReview=false,scenarioTest=false,scenarioNetTest=false,scenarioFlow=false,scenarioFirstFloor=false,scenarioEditTest=false;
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
		if (argument == L"--windowed") startFullscreen = false;
		if (argument == L"--trigger-authoring-test") triggerAuthoringTest=true;
		if (argument == L"--hiding-authoring-test") hidingAuthoringTest=true;
		if (argument == L"--content-authoring-test") contentAuthoringTest=true;
		if (argument == L"--play-spawn-audit") playSpawnAudit=1;
		if (argument == L"--play-spawn-strict") playSpawnAudit=2;
		if (argument == L"--bake-play-rigs") playSpawnAudit=3;
		if (argument == L"--export-content-prefabs") contentKit=1;
		if (argument == L"--component-map-test") contentKit=2;
		if (argument == L"--export-kit-variants") { ContentKitTests::variantsOnly = true; contentKit=1; }
		if (argument == L"--overview-map-test") contentKit=3;
		if (argument == L"--prefabize-1f") prefabize=1;
		if (argument == L"--prefabize-b1f") prefabize=2;
		if (argument == L"--spread-b1") prefabize=4;
		if (argument == L"--resave-map") { SpreadBasement::resaveOnly = true; prefabize=4; }
		if (argument == L"--view-power") ContentKitTests::viewPower = true;
		if (argument.starts_with(L"--view-at=")) { std::wstringstream list{std::wstring(argument.substr(10))}; std::wstring one; while (std::getline(list, one, L';')) { std::array<float,4> v{}; if (swscanf_s(one.c_str(), L"%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]) == 4) ContentKitTests::views.push_back(v); } }
		if (argument == L"--prefabize-rest") prefabize=3;
		if (argument == L"--hide-camera-test") { ContentKitTests::hideCamera = true; contentKit=3; }
		if (argument.starts_with(L"--play-map-test=")) { const auto text=std::filesystem::path(argument.substr(16)).generic_u8string(); ContentKitTests::playMap.assign(text.begin(),text.end()); contentKit=3; }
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
		if(argument==L"--level-scenario-b1-review"){scenarioReview=true;scenarioB1Review=true;}
		if(argument==L"--level-scenario-guide-test")scenarioGuide=true;
		if(argument==L"--level-scenario-rules-test") return LevelScenarioTests::Rules();
		if(argument==L"--level-scenario-test")scenarioTest=true;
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
			return RunBabyDollAudioPreview();
		}
		if (argument == L"--babydoll-test")
		{
			return PrototypeTests::Run();
		}
		if (argument == L"--third-person")
		{
			runThirdPerson = true;
		}
		if (argument == L"--third-person-test")
		{
			return ThirdPersonTests::Run();
		}
		if (argument == L"--editor" || argument == L"--asset-editor")
		{
			runEditor = true;
		}
	}

	Engine engine(stockLevelReview ? nullptr : &RegisterGameComponentTypes);
	if(prefabize==4){try{SpreadBasement tool;return engine.Run(tool);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(prefabize){try{PrefabizeLevel tool(prefabize==3?PrefabizeLevel::Mode::Rest:prefabize==2?PrefabizeLevel::Mode::Basement:PrefabizeLevel::Mode::FirstFloor);return engine.Run(tool);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(contentKit){try{ContentKitTests tests(contentKit==1,contentKit==3);return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(playSpawnAudit){try{PlaySpawnAuditTests tests(playSpawnAudit);return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(contentAuthoringTest){try{ContentAuthoringTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(hidingAuthoringTest){try{HidingAuthoringTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(triggerAuthoringTest){try{TriggerAuthoringTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(windowTest){try{GamePlayWindowTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioGuide){try{LevelScenarioGuideTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(playerCharacterCapture){try{PlayerCharacterCaptureTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioReview){try{LevelScenarioReviewTests tests(scenarioB1Review);return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioEditTest){try{LevelScenarioEditTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioFlow){try{LevelScenarioFlowTests tests(scenarioFirstFloor,scenarioArtSwap);return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioNetTest){onlineLaunch.autoTest=true;onlineLaunch.v4Scenario=false;try{PrototypeMapTests tests(onlineLaunch,true);return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioTest){try{LevelScenarioTests tests;return engine.Run(tests);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if (testPrototypeNet)
	{
		onlineLaunch.autoTest = true; onlineLaunch.v4Scenario = !onlineLaunch.expectReject;
		if (onlineLaunch.autoTestSeconds == 45) { onlineLaunch.autoTestSeconds = 22; }
		try { PrototypeMapTests tests(onlineLaunch); return engine.Run(tests); }
		catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
	}
	if (testPrototype) { try { PrototypeMapTests tests; return engine.Run(tests); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; } }
	if(walkModeTest)
	{
		try{WalkModeTests tests;return engine.Run(tests);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(editorPlayTest)
	{
		try{LevelEditorPlayTests tests;return engine.Run(tests);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(walkLevel)
	{
		try{LevelWalkApplication walk(walkPath,walkTest,walkCapture);return engine.Run(walk);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(!reviewLevel.empty())
	{
		try { LevelReviewApplication review(reviewLevel);return engine.Run(review); }
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if (runEditor)
	{
		// 편집하려고 여는 실행이라 창 모드로 시작한다. 전체 화면은 F11로 켠다.
		LevelEditorApplication editor(onlineLaunch,false);
		return engine.Run(editor);
	}

	if (runThirdPerson)
	{
		GameApplication game;
		return engine.Run(game);
	}

	LevelEditorApplication editor(onlineLaunch,startFullscreen);
	return engine.Run(editor);
}
