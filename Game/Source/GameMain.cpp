#include "Engine.h"
#include "GameLaunch.h"

#include <string>
#include <string_view>
#include <cstdio>
#include <exception>
#include <functional>

int wmain(int argc, wchar_t* argv[])
{
#if SE_WITH_EDITOR
	bool runEditor = false;
#endif
	bool startFullscreen = true;
	bool runThirdPerson = false;
	BabyDollOnlineLaunch onlineLaunch;
	for (int index = 1; index < argc; ++index)
	{
		const std::wstring_view argument(argv[index]);
		if (argument == L"--windowed") startFullscreen = false;
		// BabyDoll 온라인 협동: --net-host, --net-join=<IPv4>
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
		if (argument == L"--third-person")
		{
			runThirdPerson = true;
		}
#if SE_WITH_EDITOR
		if (argument == L"--editor" || argument == L"--asset-editor")
		{
			runEditor = true;
		}
#endif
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
#if SE_WITH_EDITOR
	if (runEditor)
	{
		// 편집하려고 여는 실행이라 창 모드로 시작한다. 전체 화면은 F11로 켠다.
		run = [&](Engine& e) { return GameLaunch::RunEditor(e, onlineLaunch); };
	}
	else
#endif
	if (runThirdPerson) { run = [](Engine& e) { return GameLaunch::RunThirdPerson(e); }; }
	else
	{
		// 인수 없는 실행과 온라인 실행은 게임 시작이다. 전체 화면으로 시작하며 --windowed로 끈다. 에디터는 --editor로 연다.
		if (startFullscreen) { windowMode = WindowMode::WindowedFullscreen; }
		run = guarded([&](Engine& e) { return GameLaunch::RunGameStart(e, onlineLaunch); });
	}

	Engine engine(&GameLaunch::RegisterComponents, windowMode);
	return run(engine);
}
