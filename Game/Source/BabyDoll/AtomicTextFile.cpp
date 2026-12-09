#include "AtomicTextFile.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>
#include <limits>
#include <string>

bool WriteAtomicTextFile(const std::filesystem::path &path,
                         std::string_view text) {
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  if (error)
    return false;
  const auto prefix = path.wstring() + L".tmp-" +
                      std::to_wstring(GetCurrentProcessId()) + L"-" +
                      std::to_wstring(GetCurrentThreadId()) + L"-" +
                      std::to_wstring(GetTickCount64()) + L"-";
  std::filesystem::path temporary;
  HANDLE file = INVALID_HANDLE_VALUE;
  for (unsigned attempt = 0; attempt < 64; ++attempt) {
    temporary = prefix + std::to_wstring(attempt);
    file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                       FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE)
      break;
    if (GetLastError() != ERROR_FILE_EXISTS &&
        GetLastError() != ERROR_ALREADY_EXISTS)
      return false;
  }
  if (file == INVALID_HANDLE_VALUE)
    return false;
  bool ok = true;
  std::size_t offset = 0;
  while (ok && offset < text.size()) {
    const DWORD chunk = static_cast<DWORD>(
        (std::min)(text.size() - offset,
                   std::size_t((std::numeric_limits<DWORD>::max)())));
    DWORD written = 0;
    ok = WriteFile(file, text.data() + offset, chunk, &written, nullptr) !=
             FALSE &&
         written > 0;
    offset += written;
  }
  if (ok)
    ok = FlushFileBuffers(file) != FALSE;
  if (!CloseHandle(file))
    ok = false;
  if (ok)
    ok = MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) !=
         FALSE;
  if (!ok)
    DeleteFileW(
        temporary.c_str()); // Only this call's exclusively created file.
  return ok;
}
