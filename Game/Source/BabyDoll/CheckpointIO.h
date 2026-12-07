#pragma once
#include <filesystem>
#include <string>
#include <string_view>
struct PrototypeCheckpoint;
std::string EncodePrototypeCheckpoint(const PrototypeCheckpoint& state);
bool DecodePrototypeCheckpoint(std::string_view json, PrototypeCheckpoint& state);
bool WritePrototypeCheckpoint(const std::filesystem::path& path, const PrototypeCheckpoint& state);
bool ReadPrototypeCheckpoint(const std::filesystem::path& path, PrototypeCheckpoint& state);
