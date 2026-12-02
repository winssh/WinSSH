// Session log files (Ctrl+] l, --log, profile "log") and on-screen timestamps (Ctrl+] t).
#pragma once

#include "highlight/VtScanner.h"
#include "log/LogText.h"

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace winssh::log
{

// %WINSSH_LOG_DIR% if set (tests), else %LOCALAPPDATA%\WinSSH\logs.
std::filesystem::path LogDir();

// "<name>-YYYYMMDD-HHMMSS.log" in `dir` (with -2, -3, ... if it exists); `name` is made file-safe.
std::filesystem::path NewLogPath(const std::filesystem::path &dir, const std::string &name);

// The server's output only (never what you type), as plain text. Lives across reconnects.
class SessionLog
{
public:
    // `name`: profile id or host, used in file names; `title`: "root@10.0.0.115 (profile cb2)".
    SessionLog(std::string name, std::string title, bool timestamps);
    ~SessionLog();
    SessionLog(const SessionLog &) = delete;
    SessionLog &operator=(const SessionLog &) = delete;

    // Starts a new file in LogDir() (or `dir`). Returns false and sets *error on failure.
    bool Start(std::string *error, const std::filesystem::path &dir = {});
    void Stop();
    bool IsOn() const { return file_ != nullptr; }
    const std::filesystem::path &Path() const { return path_; }

    void Write(std::string_view serverOutput);
    void Marker(std::string_view text);

    // Set when a write failed (disk full, the drive is gone): the log was closed then. Returns
    // the reason once ("cannot write <path>: ..."), so the session can say the log stopped.
    std::string TakeFailure();

private:
    void Append(const std::string &text);

    std::string name_;
    std::string title_;
    bool timestamps_;
    std::unique_ptr<LineAssembler> lines_;
    std::FILE *file_ = nullptr;
    std::filesystem::path path_;
    std::string failure_;
};

// Adds "[HH:MM:SS.mmm] " in gray at the start of each output line on screen, when enabled. Never
// inside a full-screen app (alternate screen); keeps the server's colors after the prefix. Always
// tracks the state, so it can be switched on in the middle of a session.
class ScreenTimestamper
{
public:
    using Clock = LineAssembler::Clock;
    explicit ScreenTimestamper(Clock clock = NowTimeText);

    std::string Process(std::string_view bytes);
    void SetEnabled(bool on) { enabled_ = on; }
    bool Enabled() const { return enabled_; }
    bool InAltScreen() const { return altScreen_; }
    // A new connection starts on a fresh line, outside the alternate screen, default colors.
    void Reset();

private:
    Clock clock_;
    highlight::VtScanner scanner_;
    std::string out_;
    std::string activeSgr_;
    bool enabled_ = false;
    bool atLineStart_ = true;
    bool altScreen_ = false;
};

} // namespace winssh::log
