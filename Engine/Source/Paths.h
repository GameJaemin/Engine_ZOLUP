#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** 자산 파일 경로와 조회 키를 다룬다. */
namespace Paths
{
	/**
	 * 저장소 루트 폴더를 구한다. 실행 파일이 Directory.Build.props의 OutDir(Binaries 아래)에 있어야 하며,
	 * 아니면 출력값을 유지하고 false를 반환한다.
	 * 저장소의 원본 폴더를 가리키므로 개발 중 실행에서만 동작한다.
	 */
	bool GetRootDirectory(std::filesystem::path& outPath);

	/**
	 * 저장소 루트 기준 UTF-8 상대 경로(예: Game/Content/Meshes/Box.gltf)를 절대 경로로 바꾼다.
	 * GetRootDirectory가 실패하면 출력값을 유지하고 false를 반환한다.
	 */
	bool GetAbsolutePath(std::string_view relativePath, std::filesystem::path& outPath);

	/**
	 * 저장소 루트 기준 UTF-8 상대 경로를 디스크에 있는 실제 이름의 대소문자로 바꿔 반환한다. 구분자는 /다.
	 * 디스크를 조회한다. 파일이 없거나, 빈 경로, 절대 경로, 루트 밖 경로이거나, *나 ?가 있으면 nullopt를 반환한다.
	 * 대소문자를 구분하는 폴더는 PathConvention에 따라 지원하지 않는다.
	 */
	std::optional<std::string> FindDiskPath(std::string_view relativePath);

	/**
	 * UTF-8 자산 경로의 .과 ..을 정리하고 구분자를 /로 통일해 조회 키를 만든다.
	 * ASCII A-Z만 소문자로 바꾼다. 파일을 열 때는 원래 경로를 사용한다.
	 */
	std::string MakeAssetKey(std::string_view path);

	// 에셋 경로 규칙이다. 파일 하나가 에셋 하나면 "파일경로"이고, 파일 안의 에셋이면 "파일경로|하위이름"이다.
	// '|'는 Windows 파일 이름에 쓸 수 없으므로, 에셋 타입을 몰라도 '|'가 있으면 항상 그 자리에서 나눌 수 있다.
	inline constexpr char SubAssetSeparator = '|';

	/** 파일 안의 에셋 경로를 만든다. */
	std::string MakeSubAssetPath(std::string_view filePath, std::string_view subAssetName);

	/** 마지막 구분 기호로 파일 경로와 하위 이름을 나눈다. 구분 기호가 없으면(파일 하나가 에셋 하나) nullopt를 반환한다. */
	std::optional<std::pair<std::string_view, std::string_view>> SplitSubAssetPath(std::string_view path);

	// 엔진이 만든 하위 이름에 쓰는 글자다. "#3"은 이름 없는 3번, "Arm#2"는 Arm이라는 이름의 둘째다.
	// 파일 안 이름에서 온 부분에는 이 글자가 나오지 않는다(MakeSubAssetNames가 바꿔 적는다).
	inline constexpr char SubAssetNumberMarker = '#';

	/**
	 * 파일 안 에셋들의 이름을 받아 같은 순서로 하위 이름을 만든다. 메시끼리, 재질끼리처럼 같은 종류의 이름만 넘긴다.
	 * 이름 안의 '%', '|', '#'는 "%25", "%7C", "%23"으로 바꿔 적는다. 서로 다른 이름은 바꾼 뒤에도 다르다.
	 * 바꾼 이름이 처음 나오면 그대로, 다시 나오면 "이름#순서"(2부터)다. 빈 이름은 "#번호"(names 안의 위치, 0부터)다. 대소문자가 다르면 다른 이름이다.
	 * 빈 이름과 겹친 이름은 첫째를 포함해 파일 안 순서에 따라 정해진다(첫째 Arm을 지우면 둘째가 "Arm"을 받는다). 겹치지 않는 이름은 순서가 바뀌어도 같다.
	 */
	std::vector<std::string> MakeSubAssetNames(const std::vector<std::string>& names);

	/**
	 * 확장자를 뺀 파일 또는 폴더 이름 하나를 검사한다. 문제가 있으면 화면에 표시할 이유를, 없으면 nullptr를 반환한다.
	 * 디스크는 조회하지 않으므로 같은 이름이 이미 있는지는 호출자가 확인한다.
	 */
	const char* FindFileNameProblem(std::string_view name);
}
