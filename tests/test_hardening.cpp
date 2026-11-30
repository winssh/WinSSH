// Tests for the fixes made before 1.0.0: settings files, history parsing, host keys, VT scanner.
#include "config/JsonFile.h"
#include "config/Profiles.h"
#include "highlight/VtScanner.h"
#include "ssh/KnownHosts.h"

#include <catch2/catch_test_macros.hpp>

#include <windows.h>

#include <filesystem>
#include <string>

using namespace winssh;
namespace fs = std::filesystem;

namespace
{

// A fresh folder under %TEMP%, removed at the end of the test.
struct TempDir
{
    fs::path path;
    TempDir()
    {
        static int n = 0;
        path = fs::temp_directory_path() /
               (L"winssh-test-" + std::to_wstring(::GetCurrentProcessId()) + L"-" + std::to_wstring(++n));
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

size_t CountFiles(const fs::path &dir)
{
    size_t n = 0;
    for (const auto &e : fs::directory_iterator(dir))
        n += e.is_regular_file() ? 1 : 0;
    return n;
}

} // namespace

TEST_CASE("WriteTextFileAtomic replaces the file and leaves no temporary file", "[files]")
{
    TempDir dir;
    const fs::path file = dir.path / L"sub" / L"profiles.json";
    std::string error;
    REQUIRE(config::WriteTextFileAtomic(file, "first", &error));
    REQUIRE(config::WriteTextFileAtomic(file, "second", &error));
    CHECK(config::ReadTextFile(file) == std::optional<std::string>("second"));
    CHECK(CountFiles(file.parent_path()) == 1);
}

TEST_CASE("ReadTextFile tells a missing file apart from an unreadable one", "[files]")
{
    TempDir dir;
    std::string error;
    CHECK_FALSE(config::ReadTextFile(dir.path / L"none.json", &error));
    CHECK(error.empty());

    // A folder where the file should be: it exists but cannot be read as a file.
    CHECK_FALSE(config::ReadTextFile(dir.path, &error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("LoadProfiles reports an unreadable profiles file, so it is not overwritten", "[files]")
{
    TempDir dir;
    CHECK(config::LoadProfiles(dir.path / L"none.json").errors.empty());
    CHECK_FALSE(config::LoadProfiles(dir.path).errors.empty());
}

TEST_CASE("SettingsLock can be taken again after it is released", "[files]")
{
    {
        const config::SettingsLock first;
    }
    const config::SettingsLock second; // would wait 5 s if the first was not released
    SUCCEED();
}

TEST_CASE("ParseHistory skips fields of the wrong type instead of throwing", "[history]")
{
    const auto recent = config::ParseHistory(R"({"version":1,"recent":[
        {"host":"a","port":"22"},
        {"host":"b","port":22,"user":5,"profileId":[],"lastConnected":{}},
        {"host":"c","port":4294967318},
        {"host":"d"}
    ]})");
    REQUIRE(recent.size() == 2);
    CHECK(recent[0].host == "b");
    CHECK(recent[0].user.empty());
    CHECK(recent[0].profileId.empty());
    CHECK(recent[1].host == "d");
    CHECK(recent[1].port == 22);
}

TEST_CASE("ParseProfiles rejects numbers too large for an int", "[profiles]")
{
    const auto pf = config::ParseProfiles(R"({"version":1,"profiles":[{"id":"x","host":"h","port":4294967318}]})");
    CHECK(pf.profiles.empty());
    REQUIRE_FALSE(pf.errors.empty());
}

TEST_CASE("SameProfileId ignores case like Credential Manager", "[profiles]")
{
    CHECK(config::SameProfileId("CB2", "cb2"));
    CHECK_FALSE(config::SameProfileId("cb2", "cb3"));
    CHECK_FALSE(config::SameProfileId("cb2", "cb2-lab"));
}

TEST_CASE("IsRevokedKey finds @revoked lines for the key", "[hostkey]")
{
    const std::string text = "host1 ssh-ed25519 AAAAgood\n"
                             "@revoked * ssh-ed25519 AAAAbad= old lab key\r\n"
                             "@cert-authority * ssh-ed25519 AAAAca\n";
    CHECK(ssh::IsRevokedKey(text, "AAAAbad"));
    CHECK_FALSE(ssh::IsRevokedKey(text, "AAAAgood"));
    CHECK_FALSE(ssh::IsRevokedKey(text, "AAAAca"));
    CHECK_FALSE(ssh::IsRevokedKey("", "AAAAbad"));
}

TEST_CASE("VtScanner does not swallow text after ESC and a long run of spaces", "[vt]")
{
    std::string text;
    highlight::VtScanner s([&](std::string_view t) { text += t; }, [](std::string_view, highlight::ControlKind) {});
    s.Feed("\x1b" + std::string(100, ' ') + "visible");
    CHECK(text.find("visible") != std::string::npos);
    CHECK_FALSE(s.InSequence());

    // A normal sequence with an intermediate byte still works.
    text.clear();
    s.Feed("\x1b(Bok");
    CHECK(text == "ok");
}
