#include "app/ConnectPlan.h"
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "picker/ProfileForm.h"

#include <catch2/catch_test_macros.hpp>

using namespace winssh;

namespace
{
cli::Options Parse(std::vector<std::string> args)
{
    auto r = cli::ParseCommandLine(args);
    REQUIRE(r.ok);
    return r.options;
}

const char *kProfiles = R"({"profiles": [
    {"id": "cb2", "host": "h", "onConnect": ["cd /var/log", "journalctl -f -u fc-transaction"]},
    {"id": "bad1", "host": "h", "onConnect": "ls"},
    {"id": "bad2", "host": "h", "onConnect": ["ls\nrm -rf x"]}]})";
} // namespace

TEST_CASE("On connect: profile field, errors and round trip", "[onconnect]")
{
    auto pf = config::ParseProfiles(kProfiles);
    REQUIRE(pf.profiles.size() == 1);
    CHECK(pf.profiles[0].onConnect == std::vector<std::string>{"cd /var/log", "journalctl -f -u fc-transaction"});
    CHECK(pf.errors.size() == 2); // not an array; a command with a newline

    auto again = config::ParseProfiles(config::SerializeProfiles(pf.profiles));
    REQUIRE(again.profiles.size() == 1);
    CHECK(again.profiles[0].onConnect == pf.profiles[0].onConnect);
    CHECK(config::SerializeProfiles({config::Profile{"x", "", "h"}}).find("onConnect") == std::string::npos);
}

TEST_CASE("On connect: typed as commands followed by Enter", "[onconnect]")
{
    CHECK(app::OnConnectInput({}).empty());
    CHECK(app::OnConnectInput({"cd /tmp", "", "ls -l"}) == "cd /tmp\rls -l\r");
}

TEST_CASE("On connect: flags replace or skip the profile's commands", "[onconnect]")
{
    const auto profiles = config::ParseProfiles(kProfiles).profiles;
    CHECK(app::ResolveConnect(Parse({"cb2"}), profiles).onConnect.size() == 2);
    CHECK(app::ResolveConnect(Parse({"--on-connect", "uptime", "--on-connect", "df -h", "cb2"}), profiles).onConnect ==
          std::vector<std::string>{"uptime", "df -h"});
    CHECK(app::ResolveConnect(Parse({"--no-on-connect", "cb2"}), profiles).onConnect.empty());
    CHECK(app::ResolveConnect(Parse({"--on-connect", "-v", "root@h"}), {}).onConnect ==
          std::vector<std::string>{"-v"}); // the value may start with '-'

    CHECK_FALSE(cli::ParseCommandLine({"--on-connect"}).ok);
    CHECK_FALSE(cli::ParseCommandLine({"--on-connect", "", "h"}).ok);
    CHECK_FALSE(cli::ParseCommandLine({"--on-connect", "a\nb", "h"}).ok);

    auto saved = app::ProfileFromOptions(Parse({"--save", "z", "--on-connect", "uptime", "h"}), nullptr);
    CHECK(saved.onConnect == std::vector<std::string>{"uptime"});
    CHECK(app::ProfileFromOptions(Parse({"--save", "z", "--no-on-connect", "h"}), &saved).onConnect.empty());
    CHECK(app::ProfileFromOptions(Parse({"--save", "z", "--log", "h"}), &saved).onConnect == saved.onConnect);
}

TEST_CASE("On connect: the dialog edits one command per line", "[onconnect]")
{
    config::Profile p;
    p.id = "cb2";
    p.host = "h";
    p.onConnect = {"cd /var/log", "journalctl -f"};
    auto form = picker::FormFromProfile(p, false);
    CHECK(form.onConnect == "cd /var/log\r\njournalctl -f");

    form.onConnect = "  uptime  \r\n\r\ndf -h\nfree\r\n";
    CHECK(picker::ProfileFromForm(form, &p).onConnect == std::vector<std::string>{"uptime", "df -h", "free"});
    form.onConnect.clear();
    CHECK(picker::ProfileFromForm(form, &p).onConnect.empty());
}
