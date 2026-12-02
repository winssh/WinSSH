// Puts back the stub Windows Terminal keeps in its settings.json for a fragment profile, when
// Terminal would otherwise hide that profile for good.
//
// Terminal lists every fragment profile it has seen in state.json ("generatedProfiles") and keeps a
// stub for it in settings.json ({"guid", "hidden": false, "name", "source": "WinSSH"}). When the
// profile leaves the fragment, Terminal drops the stub. When the same GUID comes back later (a
// WinSSH profile id used again: added again, imported, or another profile renamed to it), Terminal
// finds the GUID in state.json but no stub, takes it as "deleted by the user" and hides it.
//
// So when a GUID enters the fragment, and only then, the stub is put back if state.json remembers
// the GUID and settings.json has no entry for it. A profile that stays in the fragment is never
// touched, so one the user deleted in Terminal's settings stays deleted.
//
// Terminal also copies the profile's name into the stub the first time it sees it, and from then on
// the stub's name wins over the fragment's. The GUID comes from the profile id, so a WinSSH profile
// whose name changed would keep its old name in the menu. So when an entry's name changes in the
// fragment, and only then, the stub's "name" is set to the new one. A name the user gave the entry
// in Terminal's settings is kept until the WinSSH profile's name changes.
//
// The rest of settings.json is kept byte for byte (comments, formatting, order): the text is
// edited in place, the file is not re-serialized.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace winssh::wt
{

struct StubEdit
{
    bool ok = false;     // the text was understood
    bool added = false;  // a stub was inserted
    std::string text;    // the new content (ok == true)
    std::string error;   // ok == false: why (the file must not be changed)
};

// Adds the stub Windows Terminal writes for a fragment profile at the end of the profile list,
// unless an entry with that guid is there already (maybe hidden by the user: kept as it is).
StubEdit AddFragmentStub(std::string_view settingsJson, std::string_view guid, std::string_view name);

struct FragmentEntry
{
    std::string guid;
    std::string name;
};

struct StubRename
{
    bool ok = false;                   // the text was understood
    std::vector<std::string> renamed;  // new names of the stubs that were changed
    std::string text;                  // the new content (ok == true)
    std::string error;                 // ok == false: why (the file must not be changed)
};

// Sets "name" of every stub with "source": "WinSSH" whose guid (any case) is in `entries` to the
// entry's name. Stubs without a "name", entries of another source, and other GUIDs are left alone;
// nothing is added or removed.
StubRename RenameFragmentStubs(std::string_view settingsJson, const std::vector<FragmentEntry> &entries);

// True if state.json lists guid in "generatedProfiles".
bool StateRemembersProfile(std::string_view stateJson, std::string_view guid);

// The {guid, name} of each profile in a fragment written by BuildFragment; empty if it is not one.
std::vector<FragmentEntry> FragmentEntries(std::string_view fragmentJson);

// Entries of `now` whose guid is not in `before` (GUIDs compared without case).
std::vector<FragmentEntry> NewEntries(const std::vector<FragmentEntry> &before, const std::vector<FragmentEntry> &now);

// Entries of `now` whose guid is in `before` with another name.
std::vector<FragmentEntry> RenamedEntries(const std::vector<FragmentEntry> &before,
                                          const std::vector<FragmentEntry> &now);

// settings.json of each Windows Terminal variant that exists (Store, Preview, unpackaged), or only
// %WINSSH_WT_SETTINGS% when set (tests). state.json is the file next to it.
std::vector<std::filesystem::path> SettingsPaths();

// For each settings.json: adds the stubs of `added` entries that Terminal would hide, and sets the
// stub names of `renamed` entries (see above). A file is only rewritten when something changed,
// after a copy of it next to it (settings.json.winssh.bak). Returns the names of the entries put
// back and renamed, and an error message for files that could not be read or changed (empty when
// all went well).
struct StubUpdate
{
    std::vector<std::string> restored;
    std::vector<std::string> renamed;
    std::string error;
};
StubUpdate UpdateTerminalStubs(const std::vector<FragmentEntry> &added, const std::vector<FragmentEntry> &renamed);

} // namespace winssh::wt
