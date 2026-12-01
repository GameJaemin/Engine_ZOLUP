#include "Hash.h"

#include <Windows.h>
#include <bcrypt.h>

bool HashSHA256(std::span<const std::byte> bytes, std::array<std::uint8_t, 32>& outHash)
{
	// BCryptHash는 입력 크기를 32비트(ULONG)로 받는다.
	if (bytes.size() > ULONG_MAX) { return false; }

	// BCRYPT_SHA256_ALG_HANDLE은 Windows가 미리 열어 둔 SHA-256 핸들이라 열고 닫을 필요가 없다.
	// BCryptHash는 입력을 바꿀 수 있는 바이트 포인터로 받지만 읽기만 하므로 const를 벗겨 넘긴다.
	std::array<std::uint8_t, 32> hash{};
	const NTSTATUS status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())), static_cast<ULONG>(bytes.size()), hash.data(), static_cast<ULONG>(hash.size()));
	if (!BCRYPT_SUCCESS(status)) { return false; }

	outHash = hash;
	return true;
}
