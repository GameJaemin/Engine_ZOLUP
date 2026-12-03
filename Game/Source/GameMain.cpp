#include "EditorApplication.h"
#include "Engine.h"
#include "GameApplication.h"
#include "ThirdPerson/ThirdPersonTests.h"
#include "BabyDoll/BabyDollApplication.h"
#include "BabyDoll/BabyDollOnline.h"
#include "BabyDoll/PrototypeTests.h"
#include "BabyDoll/ContentSceneIntegrationTests.h"

#include <string>
#include <string_view>
#include <cstdio>

namespace
{
	/** 게임 컴포넌트 타입을 모두 등록한다. 어떤 Application으로 실행하든 Engine이 호출한다. */
	bool RegisterGameComponentTypes(ComponentTypeRegistry&)
	{
		return RegisterPrototypeLightType();
	}
}

int wmain(int argc, wchar_t* argv[])
{
	bool runContents = false;
	bool runEditor = false;
	bool runContentEditor = false;
	bool runThirdPerson = false;
	BabyDollOnlineLaunch onlineLaunch;
	for (int index = 1; index < argc; ++index)
	{
		const std::wstring_view argument(argv[index]);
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

	Engine engine(&RegisterGameComponentTypes);
	if (!runContents && runEditor)
	{
		EditorApplication editor;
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
