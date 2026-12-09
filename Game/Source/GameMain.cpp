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

int wmain(int argc, wchar_t* argv[])
{
	bool triggerAuthoringTest=false;
	bool widgetCaptureTest=false;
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
	bool playerCharacterCapture=false;
	bool scenarioB1Review=false,scenarioGuide=false,scenarioReview=false,scenarioTest=false,scenarioNetTest=false,scenarioFlow=false,scenarioFirstFloor=false,scenarioEditTest=false,scenarioFloorsOnly=false;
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
		if(argument==L"--level-scenario-b1-review"){scenarioReview=true;scenarioB1Review=true;}
		if(argument==L"--level-scenario-guide-test")scenarioGuide=true;
		if(argument==L"--level-scenario-rules-test") return GameLaunch::RunScenarioRules();
		if(argument==L"--level-scenario-test")scenarioTest=true;
		if(argument==L"--level-scenario-floor-test"){scenarioTest=true;scenarioFloorsOnly=true;}
		if(argument==L"--uiux-v5-test")widgetCaptureTest=true;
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

	Engine engine(stockLevelReview ? nullptr : &GameLaunch::RegisterComponents);
	if(editorTitleTest){try{return GameLaunch::RunEditorTitle(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(gameStartTest){try{return GameLaunch::RunGameStart(engine,onlineLaunch,false,true);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(widgetCaptureTest){try{return GameLaunch::RunWidgetCapture(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(prefabize==4){try{return GameLaunch::RunSpreadBasement(engine, resaveOnly);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(prefabize){try{return GameLaunch::RunPrefabize(engine, prefabize);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(contentKit){try{return GameLaunch::RunContentKit(engine, contentKit==1, contentKit==3, contentKitOptions);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(playSpawnAudit){try{return GameLaunch::RunPlaySpawnAudit(engine, playSpawnAudit);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(contentAuthoringTest){try{return GameLaunch::RunContentAuthoring(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(hidingAuthoringTest){try{return GameLaunch::RunHidingAuthoring(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(triggerAuthoringTest){try{return GameLaunch::RunTriggerAuthoring(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(windowTest){try{return GameLaunch::RunWindowTests(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioGuide){try{return GameLaunch::RunScenarioGuide(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(playerCharacterCapture){try{return GameLaunch::RunPlayerCapture(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioReview){try{return GameLaunch::RunScenarioReview(engine, scenarioB1Review);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioEditTest){try{return GameLaunch::RunScenarioEdit(engine);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioFlow){try{return GameLaunch::RunScenarioFlow(engine, scenarioFirstFloor, scenarioArtSwap);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioNetTest){onlineLaunch.autoTest=true;onlineLaunch.v4Scenario=false;try{return GameLaunch::RunPrototypeMap(engine, onlineLaunch, true);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if(scenarioTest){try{return GameLaunch::RunScenario(engine,scenarioFloorsOnly);}catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
	if (testPrototypeNet)
	{
		onlineLaunch.autoTest = true; onlineLaunch.v4Scenario = !onlineLaunch.expectReject;
		if (onlineLaunch.autoTestSeconds == 45) { onlineLaunch.autoTestSeconds = 22; }
		try { return GameLaunch::RunPrototypeMap(engine, onlineLaunch); }
		catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
	}
	if (testPrototype) { try { return GameLaunch::RunPrototypeMap(engine); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; } }
	if(walkModeTest)
	{
		try{return GameLaunch::RunWalkModeTests(engine);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(editorPlayTest)
	{
		try{return GameLaunch::RunEditorPlayTests(engine);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(walkLevel)
	{
		try{return GameLaunch::RunWalk(engine, walkPath, walkTest, walkCapture);}
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if(!reviewLevel.empty())
	{
		try { return GameLaunch::RunReview(engine, reviewLevel); }
		catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
	}
	if (runEditor)
	{
		// 편집하려고 여는 실행이라 창 모드로 시작한다. 전체 화면은 F11로 켠다.
		return GameLaunch::RunEditor(engine, onlineLaunch, false);
	}

	if (runThirdPerson)
	{
		return GameLaunch::RunThirdPerson(engine);
	}

	if (!onlineLaunch.host && !onlineLaunch.join)
	{
		return GameLaunch::RunEditor(engine, onlineLaunch, false);
	}
	try { return GameLaunch::RunGameStart(engine, onlineLaunch, startFullscreen); }
	catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
}
