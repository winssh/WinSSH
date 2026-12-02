#include "log/SessionLog.h"

#include "util/Utf8.h"

#include <share.h>
#include <windows.h>

#include <cctype>
#include <cerrno>
#include <cstring>
#include <chrono>
#include <ctime>

namespace winssh::log
{
namespace
{

std::wstring GetEnv(const wchar_t *name)
{
    const DWORD n = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (n <= 1)
        return {};
    std::wstring v(n, L'\0');
    v.resize(::GetEnvironmentVariableW(name, v.data(), n));
    return v;
}

std::string LocalStamp(const char *format)
{
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), format, &local);
    return buf;
}

std::string SafeName(const std::string &name)
{
    std::string out;
    for (char c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        out += (std::isalnum(u) || c == '.' || c == '_' || c == '-') ? c : '_';
    }
    return out.empty() ? "session" : out;
}

bool ResetsAll(std::string_view sgr)
{
    const std::string_view params = sgr.substr(2, sgr.size() - 3);
    return params.empty() || params == "0" || params.rfind("0;", 0) == 0;
}

} // namespace

std::filesystem::path LogDir()
{
    const std::wstring custom = GetEnv(L"WINSSH_LOG_DIR");
    if (!custom.empty())
        return std::filesystem::path(custom);
    return std::filesystem::path(GetEnv(L"LOCALAPPDATA")) / L"WinSSH" / L"logs";
}

std::filesystem::path NewLogPath(const std::filesystem::path &dir, const std::string &name)
{
    const std::string base = SafeName(name) + "-" + LocalStamp("%Y%m%d-%H%M%S");
    std::filesystem::path p = dir / util::Utf8ToWide(base + ".log");
    std::error_code ec;
    for (int n = 2; std::filesystem::exists(p, ec); ++n)
        p = dir / util::Utf8ToWide(base + "-" + std::to_string(n) + ".log");
    return p;
}

SessionLog::SessionLog(std::string name, std::string title, bool timestamps)
    : name_(std::move(name)), title_(std::move(title)), timestamps_(timestamps)
{
}

SessionLog::~SessionLog()
{
    Stop();
}

bool SessionLog::Start(std::string *error, const std::filesystem::path &dir)
{
    Stop();
    failure_.clear();
    const std::filesystem::path folder = dir.empty() ? LogDir() : dir;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    path_ = NewLogPath(folder, name_);
    // Shared for reading, so the log can be followed while it is written (Get-Content -Wait, an
    // editor); _wfopen_s would lock it.
    file_ = _wfsopen(path_.c_str(), L"wb", _SH_DENYWR);
    if (!file_)
    {
        file_ = nullptr;
        if (error)
            *error = "cannot create " + util::WideToUtf8(path_.wstring());
        return false;
    }
    lines_ = std::make_unique<LineAssembler>(timestamps_);
    Append("# WinSSH session log: " + title_ + ", started " + LocalStamp("%Y-%m-%d %H:%M:%S") + "\r\n");
    if (!file_)
    {
        if (error)
            *error = TakeFailure();
        return false;
    }
    return true;
}

void SessionLog::Stop()
{
    if (!file_)
        return;
    Append(lines_->Flush());
    Append("# log closed " + LocalStamp("%Y-%m-%d %H:%M:%S") + "\r\n");
    if (!file_)
        return; // a failed write closed it
    std::fclose(file_);
    file_ = nullptr;
    lines_.reset();
}

void SessionLog::Write(std::string_view serverOutput)
{
    if (file_)
        Append(lines_->Feed(serverOutput));
}

void SessionLog::Marker(std::string_view text)
{
    if (file_)
        Append(lines_->Marker(std::string("--- ") + std::string(text) + " ---"));
}

void SessionLog::Append(const std::string &text)
{
    if (!file_ || text.empty())
        return;
    const bool ok = std::fwrite(text.data(), 1, text.size(), file_) == text.size() &&
                    std::fflush(file_) == 0; // keep the file complete if WinSSH or the PC stops
    if (ok)
        return;
    char reason[128] = {};
    strerror_s(reason, sizeof(reason), errno);
    failure_ = "cannot write " + util::WideToUtf8(path_.wstring()) + ": " + reason;
    std::fclose(file_); // nothing more can be written to it
    file_ = nullptr;
    lines_.reset();
}

std::string SessionLog::TakeFailure()
{
    std::string f;
    f.swap(failure_);
    return f;
}

// ---- ScreenTimestamper ----

ScreenTimestamper::ScreenTimestamper(Clock clock)
    : clock_(std::move(clock)),
      scanner_(
          [this](std::string_view text) {
              if (enabled_ && atLineStart_ && !altScreen_)
                  out_ += "\x1b[0;90m[" + clock_() + "]\x1b[0m " + activeSgr_;
              atLineStart_ = false;
              out_.append(text);
          },
          [this](std::string_view seq, highlight::ControlKind kind) {
              out_.append(seq);
              switch (kind)
              {
              case highlight::ControlKind::Sgr:
                  if (ResetsAll(seq))
                      activeSgr_.assign(seq);
                  else if (activeSgr_.size() < 1024)
                      activeSgr_.append(seq);
                  break;
              case highlight::ControlKind::AltScreenOn: altScreen_ = true; break;
              case highlight::ControlKind::AltScreenOff:
                  altScreen_ = false;
                  atLineStart_ = true; // the shell prompt comes back on a fresh line
                  break;
              case highlight::ControlKind::Other:
                  if (seq == "\n")
                      atLineStart_ = true;
                  break;
              }
          })
{
}

std::string ScreenTimestamper::Process(std::string_view bytes)
{
    scanner_.Feed(bytes);
    std::string result;
    result.swap(out_);
    return result;
}

void ScreenTimestamper::Reset()
{
    scanner_.Reset();
    activeSgr_.clear();
    atLineStart_ = true;
    altScreen_ = false;
}

} // namespace winssh::log
