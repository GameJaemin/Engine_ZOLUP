#include "EditorApplication.h"
#include "Engine.h"
#include "GameApplication.h"
#include "ThirdPerson/ThirdPersonTests.h"
#include "BabyDoll/BabyDollApplication.h"
#include "BabyDoll/BabyDollOnline.h"
#include "BabyDoll/PrototypeTests.h"
#include "BabyDoll/ContentSceneIntegrationTests.h"
#include "BabyDoll/LevelCharacterComponents.h"
#include "BabyDoll/LevelReviewApplication.h"
#include "BabyDoll/LevelWalkApplication.h"
#include "BabyDoll/LevelEditorApplication.h"
#include "BabyDoll/LevelEditorPlayTests.h"
#include "BabyDoll/PrototypeMapComponent.h"
#include "BabyDoll/PrototypeMapTests.h"

#include <string>
#include <string_view>
#include <cstdio>
#include <filesystem>

namespace
{
	struct PrototypeMapExportApplication final : IApplication
	{
		bool UsesGui() const noexcept override { return true; }
		bool OnInitialize(Engine& engine) override
		{
			if (!PrototypeMapTools::Export(engine)) { return false; }
			engine.RequestExit();
			return true;
		}
		void OnUpdate(const InputState&, float) override {}
		void OnShutdown() noexcept override {}
	};

	/** 게임 컴포넌트 타입을 모두 등록한다. 어떤 Application으로 실행하든 Engine이 호출한다. */
	bool RegisterGameComponentTypes(ComponentTypeRegistry& registry)
	{
		return RegisterPrototypeLightType() && RegisterLevelCharacterComponents(registry) && RegisterLevelCollisionComponents(registry) && RegisterLevelPrototypePresentation(registry) && RegisterLevelEditorPlayComponent(registry) && RegisterPrototypeMapComponents(registry);
	}
}

int wmain(int argc, wchar_t* argv[])
{
	bool runContents = false;
	bool exportPrototype = false, testPrototype = false, testPrototypeNet = false;
	bool runEditor = false;
	bool runContentEditor = false;
	bool runThirdPerson = false;
	std::string reviewLevel;
	bool stockLevelReview = false;
	bool walkLevel=false,walkTest=false,walkCapture=false,editorPlayTest=false;
	std::string walkPath="Game/Content/Maps/LV01_Exhibition.level.json";
	BabyDollOnlineLaunch onlineLaunch;
	for (int index = 1; index < argc; ++index)
	{
		const std::wstring_view argument(argv[index]);
		if (argument == L"--export-prototype-map") { exportPrototype = true; }
		if (argument == L"--prototype-map-test") { testPrototype = true; }
		if (argument == L"--prototype-map-net-test") { testPrototypeNet = true; }
		if (argument == L"--net-expect-reject") { onlineLaunch.expectReject = true; }
		if (argument == L"--net-test-mismatch") { onlineLaunch.mismatch = true; }
		if(argument==L"--lv01-play")walkLevel=true;
		if(argument==L"--lv01-walk-test"){walkLevel=true;walkTest=true;}
		if(argument==L"--lv01-capture"){walkLevel=true;walkTest=true;walkCapture=true;}
		if(argument==L"--lv01-editor-play-test")editorPlayTest=true;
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
		if (argument == L"--contents")
		{
			runContents = true;
		}
		if (argument == L"--babydoll-scene-transform-version")
		{
			std::puts("BabyDoll scene transforms: 1");
			return 0;
		}
		if (argument == L"--babydoll-character-content-version")
		{
			std::puts("BabyDoll character content: 1");
			return 0;
		}
		if(argument==L"--babydoll-scene-test") {Engine testEngine;ContentSceneIntegrationTests tests;return testEngine.Run(tests);}
		if (argument == L"--babydoll-gallery-export-test")
		{
			Engine testEngine;
			ContentSceneIntegrationTests tests(true);
			return testEngine.Run(tests);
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
		if (argument == L"--babydoll-editor")
		{
			runContentEditor = true;
		}
		if (argument == L"--editor" || argument == L"--asset-editor")
		{
			runEditor = true;
		}
	}

	Engine engine(stockLevelReview ? nullptr : &RegisterGameComponentTypes);
	if (testPrototypeNet)
	{
		onlineLaunch.autoTest = true; onlineLaunch.v4Scenario = !onlineLaunch.expectReject;
		if (onlineLaunch.autoTestSeconds == 45) { onlineLaunch.autoTestSeconds = 22; }
		try { PrototypeMapTests tests(onlineLaunch); return engine.Run(tests); }
		catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
	}
	if (testPrototype) { try { PrototypeMapTests tests; return engine.Run(tests); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; } }
	if (exportPrototype)
	{
		PrototypeMapExportApplication app;
		return engine.Run(app);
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
	if (!runContents && runEditor)
	{
		LevelEditorApplication editor(onlineLaunch);
		return engine.Run(editor);
	}

	if (!runContents && runThirdPerson)
	{
		GameApplication game;
		return engine.Run(game);
	}
	BabyDollApplication prototype(!runContents && runContentEditor);
	if (onlineLaunch.host || onlineLaunch.join) { prototype.ConfigureOnlineLaunch(onlineLaunch); }
	return engine.Run(prototype);
}
