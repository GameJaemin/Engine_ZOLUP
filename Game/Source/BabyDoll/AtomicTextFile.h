#pragma once
#include <filesystem>
#include <string_view>
// Same-directory, exclusive temporary file; failure leaves the previous file
// intact.
bool WriteAtomicTextFile(const std::filesystem::path &path,
                         std::string_view text);
