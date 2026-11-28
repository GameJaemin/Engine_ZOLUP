#include "ObjectID.h"

#include <Windows.h>
#include <bcrypt.h>
#include <objbase.h>

#include <array>
#include <format>

namespace
{
	// 하이픈 4개를 포함한 "8-4-4-4-12" 형식의 길이다.
	constexpr std::size_t TextLength = 36;

	// 앞 16자리는 high, 뒤 16자리는 low에 들어간다.
	constexpr std::size_t HighDigitCount = 16;

	bool IsHyphenPosition(std::size_t index)
	{
		return index == 8 || index == 13 || index == 18 || index == 23;
	}

	std::optional<std::uint64_t> ReadHexDigit(char digit)
	{
		if (digit >= '0' && digit <= '9') { return static_cast<std::uint64_t>(digit - '0'); }
		if (digit >= 'a' && digit <= 'f') { return static_cast<std::uint64_t>(digit - 'a' + 10); }
		if (digit >= 'A' && digit <= 'F') { return static_cast<std::uint64_t>(digit - 'A' + 10); }
		return std::nullopt;
	}
}

ObjectID ObjectID::Generate()
{
	GUID guid{};
	if (FAILED(CoCreateGuid(&guid))) { return {}; }

	// Windows GUID 문자열 표기와 같은 자리 순서로 담는다.
	ObjectID id;
	id.high = (static_cast<std::uint64_t>(guid.Data1) << 32) | (static_cast<std::uint64_t>(guid.Data2) << 16) | guid.Data3;
	for (const unsigned char byte : guid.Data4)
	{
		id.low = (id.low << 8) | byte;
	}
	return id;
}

ObjectID ObjectID::CreateFromName(std::string_view name)
{
	// 이름의 UTF-8 바이트를 SHA-256으로 해시한다. 같은 이름이면 항상 같은 해시가 나온다.
	// BCRYPT_SHA256_ALG_HANDLE은 Windows가 미리 열어 둔 SHA-256 핸들이라 열고 닫을 필요가 없다.
	// BCryptHash는 입력을 바꿀 수 있는 바이트 포인터로 받지만 읽기만 하므로 const를 벗겨 넘긴다.
	std::array<unsigned char, 32> hash{};
	const NTSTATUS status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(name.data())), static_cast<ULONG>(name.size()), hash.data(), static_cast<ULONG>(hash.size()));
	if (!BCRYPT_SUCCESS(status)) { return {}; }

	// 해시 앞 16바이트를 그대로 쓴다. 무작위 ID와 같은 128비트 값이며, 둘이 같아질 확률은 무시할 만큼 작다.
	// 문자열 표기의 자리 순서대로 앞 8바이트를 high에, 뒤 8바이트를 low에 담는다.
	ObjectID id;
	for (std::size_t i = 0; i < 8; ++i)
	{
		id.high = (id.high << 8) | hash[i];
		id.low = (id.low << 8) | hash[i + 8];
	}
	return id;
}

std::optional<ObjectID> ObjectID::Parse(std::string_view text)
{
	if (text.size() != TextLength) { return std::nullopt; }

	ObjectID id;
	std::size_t digitCount = 0;
	for (std::size_t index = 0; index < text.size(); ++index)
	{
		if (IsHyphenPosition(index))
		{
			if (text[index] != '-') { return std::nullopt; }
			continue;
		}

		const std::optional<std::uint64_t> value = ReadHexDigit(text[index]);
		if (!value.has_value()) { return std::nullopt; }

		std::uint64_t& part = digitCount < HighDigitCount ? id.high : id.low;
		part = (part << 4) | value.value();
		++digitCount;
	}

	if (!id.IsValid()) { return std::nullopt; }
	return id;
}

std::string ObjectID::ToString() const
{
	return std::format("{:08x}-{:04x}-{:04x}-{:04x}-{:012x}",
		high >> 32, (high >> 16) & 0xFFFF, high & 0xFFFF, low >> 48, low & 0xFFFFFFFFFFFF);
}

std::size_t std::hash<ObjectID>::operator()(const ObjectID& id) const noexcept
{
	// 무작위 ID와 이름 해시로 만든 ID 모두 비트가 고르게 퍼져 있어 합치기만 해도 고르게 퍼진다.
	return std::hash<std::uint64_t>{}(id.high ^ id.low);
}
