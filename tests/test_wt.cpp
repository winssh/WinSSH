#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "wt/Fragment.h"
#include "wt/TerminalSettings.h"

#include <windows.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

using namespace winssh;
using nlohmann::json;

TEST_CASE("GuidV5 is stable, well-formed, version 5", "[wt]")
{
    const std::string a = wt::GuidV5("winssh:profile:cb2-lab");
    CHECK(a == wt::GuidV5("winssh:profile:cb2-lab"));
    CHECK(a != wt::GuidV5("winssh:profile:cb2-lab2"));
    CHECK(std::regex_match(a, std::regex(R"(\{[0-9a-f]{8}-[0-9a-f]{4}-5[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}\})")));
}

TEST_CASE("ProfileGuid ignores id case and differs from the base profile", "[wt]")
{
    CHECK(wt::ProfileGuid("CB2-Lab") == wt::ProfileGuid("cb2-lab"));
    CHECK(wt::ProfileGuid("") != wt::ProfileGuid("cb2-lab"));
}

TEST_CASE("BuildFragment lists the picker and every profile", "[wt]")
{
    std::vector<config::Profile> ps(2);
    ps[0].id = "cb2-lab";
    ps[0].name = "CB2 lab unit";
    ps[0].host = "10.0.0.108";
    ps[0].extraJson = R"({"wtTab": {"color": "#2d7d46"}})";
    ps[1].id = "fw";
    ps[1].name = "fw";
    ps[1].host = "10.0.0.111";
    ps[1].extraJson = R"({"wtTab": {"color": "green"}})"; // invalid: ignored

    const auto j = json::parse(wt::BuildFragment(ps, std::filesystem::path(L"C:\\Program Files\\WinSSH\\WinSSH.exe")));
    const auto &list = j["profiles"];
    REQUIRE(list.size() == 3);

    CHECK(list[0]["name"] == "WinSSH");
    CHECK(list[0]["guid"] == wt::ProfileGuid(""));
    CHECK(list[0]["commandline"] == "\"C:\\Program Files\\WinSSH\\WinSSH.exe\"");
    CHECK(list[0]["icon"] == "C:\\Program Files\\WinSSH\\WinSSH.exe");

    CHECK(list[1]["name"] == "WinSSH: CB2 lab unit");
    CHECK(list[1]["guid"] == wt::ProfileGuid("cb2-lab"));
    CHECK(list[1]["commandline"] == "\"C:\\Program Files\\WinSSH\\WinSSH.exe\" cb2-lab");
    CHECK(list[1]["tabColor"] == "#2d7d46");

    CHECK(list[2]["name"] == "WinSSH: fw");
    CHECK_FALSE(list[2].contains("tabColor"));
}

TEST_CASE("ParseCommandLine: Windows Terminal options", "[cli]")
{
    CHECK(cli::ParseCommandLine({"--wt-install"}).options.action == cli::Action::WtInstall);
    CHECK(cli::ParseCommandLine({"--wt-uninstall"}).options.action == cli::Action::WtUninstall);
    CHECK_FALSE(cli::ParseCommandLine({"--wt-install", "host"}).ok);
    CHECK_FALSE(cli::ParseCommandLine({"--wt-install", "--list"}).ok);
}

// --- Stubs Windows Terminal would hide (wt/TerminalSettings) ---

namespace
{

const std::string kSettings = "\xEF\xBB\xBF{\r\n"
                              "    // my comment\r\n"
                              "    \"profiles\":\r\n"
                              "    {\r\n"
                              "        \"list\":\r\n"
                              "        [\r\n"
                              "            {\r\n"
                              "                \"guid\": \"{AAAAAAAA-0000-0000-0000-000000000000}\",\r\n"
                              "                \"name\": \"PowerShell\",\r\n"
                              "            },\r\n"
                              "        ]\r\n"
                              "    }\r\n"
                              "}\r\n";

// Sets an environment variable for the scope, puts the old value back after.
class ScopedEnv
{
public:
    ScopedEnv(const wchar_t *name, const std::wstring &value) : name_(name)
    {
        std::wstring buf(32768, L'\0');
        const DWORD n = ::GetEnvironmentVariableW(name, buf.data(), static_cast<DWORD>(buf.size()));
        had_ = n > 0 && n < buf.size();
        if (had_)
            old_.assign(buf.data(), n);
        ::SetEnvironmentVariableW(name, value.c_str());
    }
    ~ScopedEnv()
    {
        ::SetEnvironmentVariableW(name_, had_ ? old_.c_str() : nullptr);
    }
    ScopedEnv(const ScopedEnv &) = delete;
    ScopedEnv &operator=(const ScopedEnv &) = delete;

private:
    const wchar_t *name_;
    std::wstring old_;
    bool had_ = false;
};

std::string ReadAll(const std::filesystem::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

void WriteAll(const std::filesystem::path &p, const std::string &text)
{
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

config::Profile MakeProfile(const std::string &id)
{
    config::Profile p;
    p.id = id;
    p.name = id;
    p.host = "10.0.0.1";
    return p;
}

std::filesystem::path TempDir(const char *tag)
{
    auto dir = std::filesystem::temp_directory_path() /
               (std::string("winssh-") + tag + "-" + std::to_string(::GetCurrentProcessId()));
    std::filesystem::remove_all(dir);
    return dir;
}

} // namespace

TEST_CASE("AddFragmentStub appends Terminal's stub and keeps the rest of the file", "[wt]")
{
    const auto r = wt::AddFragmentStub(kSettings, "{81f6e342-b4c7-5409-ab37-fdaf157b18d2}", "WinSSH: \"CB2\"");
    REQUIRE(r.ok);
    CHECK(r.added);
    std::string expected = kSettings;
    expected.insert(expected.find("},\r\n        ]") + 1, ",\r\n"
                                                         "            {\r\n"
                                                         "                \"guid\": \"{81f6e342-b4c7-5409-ab37-fdaf157b18d2}\",\r\n"
                                                         "                \"hidden\": false,\r\n"
                                                         "                \"name\": \"WinSSH: \\\"CB2\\\"\",\r\n"
                                                         "                \"source\": \"WinSSH\"\r\n"
                                                         "            }");
    CHECK(r.text == expected);
}

TEST_CASE("AddFragmentStub leaves an existing entry alone, guid case ignored", "[wt]")
{
    const auto r = wt::AddFragmentStub(kSettings, "{aaaaaaaa-0000-0000-0000-000000000000}", "x");
    REQUIRE(r.ok);
    CHECK_FALSE(r.added);
    CHECK(r.text == kSettings);
}

TEST_CASE("AddFragmentStub: empty list, no list, broken file", "[wt]")
{
    const auto empty = wt::AddFragmentStub(R"({"profiles": {"list": []}})", "{g}", "n");
    REQUIRE(empty.ok);
    CHECK(empty.added);
    const auto j = json::parse(empty.text);
    REQUIRE(j["profiles"]["list"].size() == 1);
    CHECK(j["profiles"]["list"][0]["guid"] == "{g}");
    CHECK(j["profiles"]["list"][0]["source"] == "WinSSH");
    CHECK(j["profiles"]["list"][0]["hidden"] == false);

    const auto none = wt::AddFragmentStub(R"({"theme": "dark"})", "{g}", "n");
    CHECK(none.ok);
    CHECK_FALSE(none.added);

    const auto broken = wt::AddFragmentStub(R"({"profiles": {"list": [ )", "{g}", "n");
    CHECK_FALSE(broken.ok);
    CHECK_FALSE(broken.error.empty());
}

TEST_CASE("StateRemembersProfile reads generatedProfiles", "[wt]")
{
    const char *state = "{\n\t\"generatedProfiles\" :\n\t[\n\t\t\"{81F6E342-b4c7-5409-ab37-fdaf157b18d2}\"\n\t]\n}";
    CHECK(wt::StateRemembersProfile(state, "{81f6e342-b4c7-5409-ab37-fdaf157b18d2}"));
    CHECK_FALSE(wt::StateRemembersProfile(state, "{a148dd96-bef1-5147-9c08-f3d08df21b4b}"));
    CHECK_FALSE(wt::StateRemembersProfile("{}", "{g}"));
    CHECK_FALSE(wt::StateRemembersProfile("not json", "{g}"));
}

TEST_CASE("NewEntries: GUIDs not in the old fragment", "[wt]")
{
    const std::vector<config::Profile> before = {MakeProfile("a"), MakeProfile("B")};
    const std::vector<config::Profile> now = {MakeProfile("b"), MakeProfile("c")};
    const auto exe = std::filesystem::path(L"C:\\WinSSH.exe");
    const auto added = wt::NewEntries(wt::FragmentEntries(wt::BuildFragment(before, exe)),
                                      wt::FragmentEntries(wt::BuildFragment(now, exe)));
    REQUIRE(added.size() == 1);
    CHECK(added[0].guid == wt::ProfileGuid("c"));
    CHECK(added[0].name == "WinSSH: c");

    // No old fragment (first --wt-install): everything is new.
    CHECK(wt::NewEntries({}, wt::FragmentEntries(wt::BuildFragment(now, exe))).size() == 3);
}

TEST_CASE("WriteFragment puts back only the stubs of profiles entering the fragment", "[wt]")
{
    const auto dir = TempDir("wt-restore");
    const ScopedEnv fragments(L"WINSSH_WT_FRAGMENTS_DIR", (dir / L"Fragments").wstring());
    const ScopedEnv settingsEnv(L"WINSSH_WT_SETTINGS", (dir / L"settings.json").wstring());

    // The fragment has the picker and "kept". Terminal has seen picker, kept and "back" (removed
    // from WinSSH earlier, so Terminal dropped its stub). The user deleted "kept" in Terminal.
    std::string error;
    REQUIRE(wt::WriteFragment({MakeProfile("kept")}, &error));
    const std::string settings =
        R"({"profiles": {"list": [{"guid": ")" + wt::ProfileGuid("") + R"(", "name": "WinSSH", "source": "WinSSH"}]}})";
    WriteAll(dir / L"settings.json", settings);
    WriteAll(dir / L"state.json", R"({"generatedProfiles": [")" + wt::ProfileGuid("") + R"(", ")" +
                                      wt::ProfileGuid("kept") + R"(", ")" + wt::ProfileGuid("back") + R"("]})");

    // "back" comes back; "fresh" is new to Terminal, which adds its stub itself.
    std::string note;
    REQUIRE(wt::WriteFragment({MakeProfile("kept"), MakeProfile("back"), MakeProfile("fresh")}, &error, &note));
    CHECK(note == "shown again in Windows Terminal: WinSSH: back");

    const auto j = json::parse(ReadAll(dir / L"settings.json"));
    const auto &list = j["profiles"]["list"];
    REQUIRE(list.size() == 2);
    CHECK(list[1]["guid"] == wt::ProfileGuid("back"));
    CHECK(list[1]["name"] == "WinSSH: back");
    CHECK(ReadAll(dir / L"settings.json.winssh.bak") == settings);

    // Nothing enters the fragment: settings.json is not touched again.
    const std::string after = ReadAll(dir / L"settings.json");
    REQUIRE(wt::WriteFragment({MakeProfile("kept"), MakeProfile("back"), MakeProfile("fresh")}, &error, &note));
    CHECK(note.empty());
    CHECK(ReadAll(dir / L"settings.json") == after);

    std::filesystem::remove_all(dir);
}

TEST_CASE("RenameFragmentStubs sets the names of WinSSH stubs only", "[wt]")
{
    const std::string settings = "\xEF\xBB\xBF{\r\n"
                                 "  // comment\r\n"
                                 "  \"profiles\": {\r\n"
                                 "    \"list\": [\r\n"
                                 "      { \"guid\": \"{A1}\", \"hidden\": false, \"name\": \"WinSSH: CB2\", \"source\": \"WinSSH\" },\r\n"
                                 "      { \"guid\": \"{a2}\", \"name\": \"WinSSH: ok\", \"source\": \"WinSSH\" },\r\n"
                                 "      { \"guid\": \"{a3}\", \"name\": \"WinSerial: CB2\", \"source\": \"WinSerial\" },\r\n"
                                 "      { \"guid\": \"{a4}\", \"source\": \"WinSSH\" },\r\n"
                                 "      { \"guid\": \"{a5}\", \"name\": \"Mine\", \"commandline\": \"x.exe\" },\r\n"
                                 "    ]\r\n"
                                 "  }\r\n"
                                 "}\r\n";
    const std::vector<wt::FragmentEntry> entries = {
        {"{a1}", "WinSSH: CB2 \"lab\"\t1"}, {"{A2}", "WinSSH: ok"}, {"{a3}", "x"}, {"{a4}", "x"}, {"{a5}", "x"}};
    const auto r = wt::RenameFragmentStubs(settings, entries);
    REQUIRE(r.ok);
    REQUIRE(r.renamed.size() == 1);
    CHECK(r.renamed[0] == "WinSSH: CB2 \"lab\"\t1");

    std::string expected = settings;
    const std::string from = "\"WinSSH: CB2\"";
    expected.replace(expected.find(from), from.size(), R"("WinSSH: CB2 \"lab\"\t1")");
    CHECK(r.text == expected);

    // Already in step: nothing to do.
    const auto again = wt::RenameFragmentStubs(r.text, entries);
    REQUIRE(again.ok);
    CHECK(again.renamed.empty());
    CHECK(again.text == r.text);

    // The older "profiles" array.
    const auto old = wt::RenameFragmentStubs(R"({"profiles": [{"guid": "{g}", "name": "a", "source": "WinSSH"}]})",
                                             {{"{g}", "b"}});
    REQUIRE(old.ok);
    CHECK(json::parse(old.text)["profiles"][0]["name"] == "b");

    CHECK_FALSE(wt::RenameFragmentStubs("{ \"profiles\": ", entries).ok);
}

TEST_CASE("RenamedEntries: same GUID, another name", "[wt]")
{
    const std::vector<wt::FragmentEntry> before = {{"{A}", "WinSSH: a"}, {"{b}", "WinSSH: b"}};
    const std::vector<wt::FragmentEntry> now = {{"{a}", "WinSSH: a2"}, {"{b}", "WinSSH: b"}, {"{c}", "WinSSH: c"}};
    const auto renamed = wt::RenamedEntries(before, now);
    REQUIRE(renamed.size() == 1);
    CHECK(renamed[0].name == "WinSSH: a2");
}

TEST_CASE("WriteFragment renames a stub when the profile's name changes", "[wt]")
{
    const auto dir = TempDir("wt-rename");
    const ScopedEnv fragments(L"WINSSH_WT_FRAGMENTS_DIR", (dir / L"Fragments").wstring());
    const ScopedEnv settingsEnv(L"WINSSH_WT_SETTINGS", (dir / L"settings.json").wstring());

    auto cb2 = MakeProfile("cb2");
    auto fw = MakeProfile("fw");
    std::string error;
    REQUIRE(wt::WriteFragment({cb2, fw}, &error));
    // Terminal's stubs; the user renamed "fw" in Terminal's settings.
    const auto stub = [](const std::string &guid, const std::string &name) {
        return R"({"guid": ")" + guid + R"(", "hidden": false, "name": ")" + name + R"(", "source": "WinSSH"})";
    };
    const std::string settings = R"({"profiles": {"list": [)" + stub(wt::ProfileGuid(""), "WinSSH") + ", " +
                                 stub(wt::ProfileGuid("cb2"), "WinSSH: cb2") + ", " +
                                 stub(wt::ProfileGuid("fw"), "Firmware box") + "]}}";
    WriteAll(dir / L"settings.json", settings);

    cb2.name = "CB2 lab";
    std::string note;
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note == "renamed in Windows Terminal: WinSSH: CB2 lab");
    auto list = json::parse(ReadAll(dir / L"settings.json"))["profiles"]["list"];
    CHECK(list[1]["name"] == "WinSSH: CB2 lab");
    CHECK(list[2]["name"] == "Firmware box"); // the user's name stays: "fw" did not change
    CHECK(ReadAll(dir / L"settings.json.winssh.bak") == settings);

    // Nothing changed: settings.json is not touched.
    const std::string after = ReadAll(dir / L"settings.json");
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note.empty());
    CHECK(ReadAll(dir / L"settings.json") == after);

    // No old fragment (after --wt-uninstall): every name is set again.
    REQUIRE(wt::RemoveFragment(&error));
    REQUIRE(wt::WriteFragment({cb2, fw}, &error, &note));
    CHECK(note == "renamed in Windows Terminal: WinSSH: fw");
    list = json::parse(ReadAll(dir / L"settings.json"))["profiles"]["list"];
    CHECK(list[2]["name"] == "WinSSH: fw");

    std::filesystem::remove_all(dir);
}

TEST_CASE("WriteFragment: a broken settings.json is reported and left as it is", "[wt]")
{
    const auto dir = TempDir("wt-broken");
    const ScopedEnv fragments(L"WINSSH_WT_FRAGMENTS_DIR", (dir / L"Fragments").wstring());
    const ScopedEnv settingsEnv(L"WINSSH_WT_SETTINGS", (dir / L"settings.json").wstring());
    WriteAll(dir / L"settings.json", "{ \"profiles\": ");
    WriteAll(dir / L"state.json", R"({"generatedProfiles": [")" + wt::ProfileGuid("x") + R"("]})");

    std::string error;
    std::string note;
    REQUIRE(wt::WriteFragment({MakeProfile("x")}, &error, &note));
    CHECK(note.find("could not update Windows Terminal's settings") != std::string::npos);
    CHECK(ReadAll(dir / L"settings.json") == "{ \"profiles\": ");
    CHECK_FALSE(std::filesystem::exists(dir / L"settings.json.winssh.bak"));
    std::filesystem::remove_all(dir);
}
