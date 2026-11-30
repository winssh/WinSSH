// Data behind the profile dialog: text fields as typed, validation, conversion to a Profile.
#pragma once

#include "config/Profiles.h"

#include <optional>
#include <string>
#include <vector>

namespace winssh::picker
{

struct ProfileForm
{
    std::string id;
    std::string name;
    std::string host;
    std::string port = "22";
    std::string user;
    // Sign in with keys (identityFile; empty = default keys and agent) or with a password
    // (password, savePassword). The fields of the other mode are not saved.
    config::AuthMode auth = config::AuthMode::Key;
    std::string identityFile;
    bool savePassword = false;
    std::string password; // typed in the dialog (optional); wipe after use
    std::string highlight; // comma-separated rule sets; empty = default
    std::string keepAlive = "0";
    config::HostKeyPolicy hostKeyPolicy = config::HostKeyPolicy::Strict;
    bool legacyAlgorithms = false;
    bool autoReconnect = false;
    bool logEnabled = false;
    bool logTimestamps = true;     // times in the log file
    bool screenTimestamps = false; // times on screen
    std::string onConnect;         // commands, one per line (CRLF in the dialog)

    bool hasSavedPassword = false; // a password is already in Credential Manager
    std::string originalId;        // id of the profile being edited; empty for a new one
};

ProfileForm FormFromProfile(const config::Profile &profile, bool hasSavedPassword);
ProfileForm FormFromRecent(const config::RecentEntry &recent);

struct FormError
{
    int field = 0; // which field to focus (see ProfileDialog control ids); 0 = none
    std::string message;
};

// Field ids for FormError (the dialog maps them to controls).
enum FormField
{
    kFieldId = 1,
    kFieldHost,
    kFieldPort,
    kFieldKeepAlive,
    kFieldHighlight,
};

// Checks the form. `forSave` also requires a valid, unused id. Returns the first problem, if any.
std::optional<FormError> ValidateForm(const ProfileForm &form, const std::vector<config::Profile> &existing,
                                      bool forSave);

// Builds the profile from a valid form. `original` keeps fields the dialog does not show.
config::Profile ProfileFromForm(const ProfileForm &form, const config::Profile *original);

// A unique profile id derived from a name or host, e.g. "10.0.0.108" -> "10.0.0.108",
// "CB2 lab unit" -> "CB2-lab-unit". Runs of other characters become one '-'.
std::string SuggestId(const std::string &nameOrHost, const std::vector<config::Profile> &existing);

// The dialog's sign-in mode for a profile: password when the profile says so, or when it keeps a
// saved password and names no key file (profiles from before the "auth" field).
config::AuthMode FormAuthMode(const config::Profile &profile);

} // namespace winssh::picker
