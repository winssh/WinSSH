// Sign-in mode ("auth": key | password) and the profile dialog's name-first id.
#include "app/ConnectPlan.h"
#include "cli/CommandLine.h"
#include "config/Profiles.h"
#include "picker/ProfileForm.h"

#include <catch2/catch_test_macros.hpp>

using namespace winssh;
using config::AuthMode;

namespace
{
cli::Options Parse(std::vector<std::string> args)
{
    auto r = cli::ParseCommandLine(args);
    REQUIRE(r.ok);
    return r.options;
}
} // namespace

TEST_CASE("profiles.json auth field: default key, password kept, bad value refused", "[auth]")
{
    auto pf = config::ParseProfiles(R"({"version":1,"profiles":[
        {"id":"a","host":"h"},
        {"id":"b","host":"h","auth":"password","savePassword":true}
    ]})");
    REQUIRE(pf.errors.empty());
    CHECK(pf.profiles[0].auth == AuthMode::Key);
    CHECK(pf.profiles[1].auth == AuthMode::Password);

    const std::string text = config::SerializeProfiles(pf.profiles);
    CHECK(text.find("\"auth\": \"password\"") != std::string::npos);
    CHECK(text.find("\"auth\": \"key\"") == std::string::npos); // the default is not written
    CHECK(config::ParseProfiles(text).profiles[1].auth == AuthMode::Password);

    CHECK_FALSE(config::ParseProfiles(R"({"version":1,"profiles":[{"id":"c","host":"h","auth":"otp"}]})")
                    .errors.empty());
}

TEST_CASE("The auth option sets the plan and is saved by --save", "[auth]")
{
    CHECK_FALSE(cli::ParseCommandLine({"--auth", "otp", "h"}).ok);

    config::Profile p;
    p.id = "sw";
    p.host = "10.0.0.1";
    p.auth = AuthMode::Password;
    CHECK(app::ResolveConnect(Parse({"sw"}), {p}).auth == AuthMode::Password);
    CHECK(app::ResolveConnect(Parse({"--auth", "key", "sw"}), {p}).auth == AuthMode::Key);
    CHECK(app::ResolveConnect(Parse({"h"}), {}).auth == AuthMode::Key);

    const auto saved = app::ProfileFromOptions(Parse({"--save", "sw2", "--auth", "password", "admin@10.0.0.2"}), nullptr);
    CHECK(saved.auth == AuthMode::Password);
}

TEST_CASE("Dialog sign-in mode for existing profiles", "[auth]")
{
    config::Profile p;
    p.id = "x";
    p.host = "h";
    CHECK(picker::FormAuthMode(p) == AuthMode::Key);
    p.savePassword = true; // saved password and no key file: a password device
    CHECK(picker::FormAuthMode(p) == AuthMode::Password);
    p.identityFile = "~/.ssh/lab";
    CHECK(picker::FormAuthMode(p) == AuthMode::Key);
    p.auth = AuthMode::Password;
    CHECK(picker::FormAuthMode(p) == AuthMode::Password);
}

TEST_CASE("Only the chosen sign-in mode's fields are saved", "[auth]")
{
    picker::ProfileForm f;
    f.id = "x";
    f.host = "h";
    f.identityFile = "~/.ssh/lab";
    f.savePassword = true;

    f.auth = AuthMode::Key;
    auto key = picker::ProfileFromForm(f, nullptr);
    CHECK(key.auth == AuthMode::Key);
    CHECK(key.identityFile == "~/.ssh/lab");
    CHECK_FALSE(key.savePassword);

    f.auth = AuthMode::Password;
    auto pw = picker::ProfileFromForm(f, nullptr);
    CHECK(pw.auth == AuthMode::Password);
    CHECK(pw.identityFile.empty());
    CHECK(pw.savePassword);
}

TEST_CASE("SuggestId makes a command-line id from a display name", "[auth]")
{
    std::vector<config::Profile> ps(1);
    ps[0].id = "cb2-lab";
    CHECK(picker::SuggestId("CB2 lab unit", ps) == "CB2-lab-unit");
    CHECK(picker::SuggestId("CB2 - lab (HIL)", ps) == "CB2-lab-HIL");
    CHECK(picker::SuggestId("cb2 lab", ps) == "cb2-lab-2");
    CHECK(picker::SuggestId("!!!", ps) == "host");
}

TEST_CASE("Profile dialog checks the host before the derived id", "[auth]")
{
    picker::ProfileForm f; // nothing typed: the id is empty too
    const auto err = picker::ValidateForm(f, {}, true);
    REQUIRE(err);
    CHECK(err->field == picker::kFieldHost);
}
