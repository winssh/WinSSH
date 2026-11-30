// Small file helpers for WinSSH's JSON settings files.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace winssh::config
{

// Reads a whole file as UTF-8 text (BOM removed). std::nullopt when it does not exist or cannot be
// read; in the second case `error` (if given) says why, so callers can tell "no file yet" apart from
// "a file we must not overwrite".
std::optional<std::string> ReadTextFile(const std::filesystem::path &path, std::string *error = nullptr);

// Writes to a temporary file next to `path`, flushes it to disk, then replaces `path`, so a crash or
// power loss never leaves a half-written file and two WinSSH processes never share a temporary file.
// Creates the parent folder if needed.
bool WriteTextFileAtomic(const std::filesystem::path &path, const std::string &content, std::string *error);

// Serializes read-modify-write of the settings files between WinSSH processes (several tabs).
// Waits up to a few seconds; if the lock cannot be taken the update goes ahead anyway.
class SettingsLock
{
public:
    SettingsLock();
    ~SettingsLock();
    SettingsLock(const SettingsLock &) = delete;
    SettingsLock &operator=(const SettingsLock &) = delete;

private:
    void *mutex_ = nullptr;
    bool owned_ = false;
};

} // namespace winssh::config
