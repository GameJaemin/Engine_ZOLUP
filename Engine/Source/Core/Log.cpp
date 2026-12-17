#include "Log.h"

#include <Windows.h>

#include <format>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>

namespace
{
	LogLevel minimumLevel = LogLevel::Debug;

	const char* GetLevelName(LogLevel level)
	{
		switch (level)
		{
		case LogLevel::Debug:
			return "Debug";
		case LogLevel::Info:
			return "Info";
		case LogLevel::Warning:
			return "Warning";
		case LogLevel::Error:
			return "Error";
		default:
			return "Unknown";
		}
	}

	WORD GetLevelColor(LogLevel level, WORD originalAttributes)
	{
		WORD foreground = 0;

		switch (level)
		{
		case LogLevel::Debug:
			foreground = FOREGROUND_INTENSITY;
			break;
		case LogLevel::Warning:
			foreground = FOREGROUND_RED | FOREGROUND_GREEN
				| FOREGROUND_INTENSITY;
			break;
		case LogLevel::Error:
			foreground = FOREGROUND_RED | FOREGROUND_INTENSITY;
			break;
		default:
			return originalAttributes;
		}

		// 기존 배경색과 나머지 속성은 유지하고 글자색만 바꾼다.
		constexpr WORD ForegroundMask = FOREGROUND_RED
			| FOREGROUND_GREEN | FOREGROUND_BLUE
			| FOREGROUND_INTENSITY;

		return static_cast<WORD>((originalAttributes & ~ForegroundMask) | foreground);
	}

	void WriteConsoleText(HANDLE output, std::wstring_view text)
	{
		DWORD written = 0;
		WriteConsoleW(output, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
	}

	bool TryWriteConsoleLine(HANDLE output, const std::string& line, size_t levelOffset, size_t levelLength, LogLevel level)
	{
		DWORD consoleMode = 0;
		if (!GetConsoleMode(output, &consoleMode)) { return false; }
		if (line.size() >= static_cast<size_t>((std::numeric_limits<int>::max)())) { return false; }

		const int byteCount = static_cast<int>(line.size());
		const int wideCount = MultiByteToWideChar(CP_UTF8, 0, line.data(), byteCount, nullptr, 0);
		if (wideCount == 0) { return false; }

		std::wstring wideLine(wideCount, L'\0');
		if (MultiByteToWideChar(CP_UTF8, 0, line.data(), byteCount, wideLine.data(), wideCount) == 0) { return false; }
		// WriteConsoleW는 CRT의 텍스트 모드 줄바꿈 변환을 거치지 않는다.
		wideLine.insert(wideLine.size() - 1, 1, L'\r');

		// printf 등으로 앞서 쓴 stdout 내용이 Win32 출력보다 먼저 표시되게 한다.
		std::cout.flush();
		CONSOLE_SCREEN_BUFFER_INFO consoleInfo{};
		const int wideLevelOffset = MultiByteToWideChar(CP_UTF8, 0, line.data(), static_cast<int>(levelOffset), nullptr, 0);
		if (wideLevelOffset == 0 || !GetConsoleScreenBufferInfo(output, &consoleInfo))
		{
			WriteConsoleText(output, wideLine);
			return true;
		}

		const std::wstring_view text = wideLine;
		WriteConsoleText(output, text.substr(0, wideLevelOffset));
		const bool colorChanged = SetConsoleTextAttribute(output, GetLevelColor(level, consoleInfo.wAttributes)) != FALSE;
		// 수준 이름과 대괄호는 ASCII이므로 UTF-16에서도 길이가 같다.
		WriteConsoleText(output, text.substr(wideLevelOffset, levelLength));
		if (colorChanged) { SetConsoleTextAttribute(output, consoleInfo.wAttributes); }
		WriteConsoleText(output, text.substr(wideLevelOffset + levelLength));
		return true;
	}
}

void Log::SetMinimumLevel(LogLevel level)
{
	minimumLevel = level;
}

bool Log::IsEnabled(LogLevel level)
{
	return level >= minimumLevel;
}

void Log::Write(LogLevel level, std::string_view category, std::string_view message)
{
	if (level < minimumLevel) { return; }

	SYSTEMTIME localTime{};
	GetLocalTime(&localTime);

	std::string line = std::format("[{:02}:{:02}:{:02}.{:03}] [{}] ",
		localTime.wHour, localTime.wMinute, localTime.wSecond, localTime.wMilliseconds, category);
	const size_t levelOffset = line.size();
	std::format_to(std::back_inserter(line), "[{}]", GetLevelName(level));
	const size_t levelLength = line.size() - levelOffset;
	line += ' ';
	line += message;
	line += '\n';

	if (!TryWriteConsoleLine(GetStdHandle(STD_OUTPUT_HANDLE), line, levelOffset, levelLength, level))
	{
		std::cout << line << std::flush;
	}
}
