#include "config/JsonFile.h"

#include "util/Utf8.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace winssh::config
{
namespace
{

constexpr int kRenameTries = 10;           // another process may have the file open for a moment
constexpr DWORD kRenameRetryDelayMs = 50;
constexpr DWORD kSettingsLockTimeoutMs = 5000;

class Handle
{
public:
    explicit Handle(HANDLE h) : h_(h) {}
    ~Handle()
    {
        if (h_ != INVALID_HANDLE_VALUE)
            ::CloseHandle(h_);
    }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    HANDLE get() const { return h_; }
    bool valid() const { return h_ != INVALID_HANDLE_VALUE; }
    void close()
    {
        if (h_ != INVALID_HANDLE_VALUE)
            ::CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
    }

private:
    HANDLE h_;
};

std::string ErrorText(const std::filesystem::path &path, const char *what, DWORD e)
{
    return std::string(what) + " " + util::WideToUtf8(path.wstring()) + " (error " + std::to_string(e) + ")";
}

} // namespace

std::optional<std::string> ReadTextFile(const std::filesystem::path &path, std::string *error)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        std::error_code ec;
        if (error && std::filesystem::exists(path, ec))
            *error = "cannot read " + util::WideToUtf8(path.wstring());
        return std::nullopt;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad())
    {
        if (error)
            *error = "cannot read " + util::WideToUtf8(path.wstring());
        return std::nullopt;
    }
    std::string text = ss.str();
    if (text.rfind("\xEF\xBB\xBF", 0) == 0)
        text.erase(0, 3);
    return text;
}

bool WriteTextFileAtomic(const std::filesystem::path &path, const std::string &content, std::string *error)
{
    auto fail = [&](const std::string &msg) {
        if (error)
            *error = msg;
        return false;
    };
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    // Unique per process and call, so two tabs saving at once never write the same temporary file.
    static LONG counter = 0;
    std::filesystem::path tmp = path;
    tmp += L"." + std::to_wstring(::GetCurrentProcessId()) + L"-" +
           std::to_wstring(::InterlockedIncrement(&counter)) + L".tmp";
    {
        Handle out(::CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                 nullptr));
        if (!out.valid())
            return fail(ErrorText(tmp, "cannot write", ::GetLastError()));
        size_t done = 0;
        while (done < content.size())
        {
            const DWORD chunk = static_cast<DWORD>(std::min<size_t>(content.size() - done, 1u << 20));
            DWORD written = 0;
            if (!::WriteFile(out.get(), content.data() + done, chunk, &written, nullptr) || written == 0)
            {
                const DWORD e = ::GetLastError();
                out.close();
                std::filesystem::remove(tmp, ec);
                return fail(ErrorText(tmp, "cannot write", e));
            }
            done += written;
        }
        // The data must be on disk before the rename, or a power loss can leave an empty file.
        if (!::FlushFileBuffers(out.get()))
        {
            const DWORD e = ::GetLastError();
            out.close();
            std::filesystem::remove(tmp, ec);
            return fail(ErrorText(tmp, "cannot write", e));
        }
    }
    DWORD e = ERROR_SUCCESS;
    for (int i = 0; i < kRenameTries; ++i)
    {
        if (::MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        e = ::GetLastError();
        if (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION)
            break;
        ::Sleep(kRenameRetryDelayMs);
    }
    std::filesystem::remove(tmp, ec);
    return fail(ErrorText(path, "cannot replace", e));
}

SettingsLock::SettingsLock()
{
    mutex_ = ::CreateMutexW(nullptr, FALSE, L"Local\\WinSSH-settings");
    if (!mutex_)
        return;
    const DWORD r = ::WaitForSingleObject(mutex_, kSettingsLockTimeoutMs);
    owned_ = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED;
}

SettingsLock::~SettingsLock()
{
    if (owned_)
        ::ReleaseMutex(mutex_);
    if (mutex_)
        ::CloseHandle(mutex_);
}

} // namespace winssh::config
