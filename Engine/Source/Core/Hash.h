#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/** bytes의 SHA-256 해시 32바이트다. 같은 내용이면 항상 같은 값이다. 계산에 실패하거나 4GB 이상이면 false이며 출력은 바꾸지 않는다. */
bool HashSHA256(std::span<const std::byte> bytes, std::array<std::uint8_t, 32>& outHash);
