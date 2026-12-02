#include "wt/TerminalSettings.h"

#include "config/JsonFile.h"
#include "util/Utf8.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <sstream>
#include <utility>

namespace winssh::wt
{
namespace
{

// A value in a JSONC text: its byte range and, for objects and arrays, its members.
struct Node
{
    enum class Kind
    {
        Object,
        Array,
        String,
        Other, // number, true, false, null
    };
    Kind kind = Kind::Other;
    size_t begin = 0;
    size_t end = 0;     // one past the last byte
    std::string string; // decoded, for strings
    std::vector<std::pair<std::string, Node>> members; // objects
    std::vector<Node> items;                           // arrays

    const Node *Member(std::string_view key) const
    {
        for (const auto &m : members)
        {
            if (m.first == key)
                return &m.second;
        }
        return nullptr;
    }
};

// Windows Terminal's settings.json dialect: JSON plus // and /* */ comments and trailing commas.
class Parser
{
public:
    explicit Parser(std::string_view text) : t_(text) {}

    std::optional<Node> ParseDocument()
    {
        if (t_.substr(0, 3) == "\xEF\xBB\xBF")
            p_ = 3; // UTF-8 BOM
        Node root;
        if (!Value(root, 0))
            return std::nullopt;
        SkipSpace();
        if (p_ != t_.size())
            return Fail("unexpected text after the end");
        return root;
    }

    const std::string &Error() const
    {
        return error_;
    }

private:
    std::nullopt_t Fail(const std::string &what)
    {
        if (error_.empty())
            error_ = what + " at byte " + std::to_string(p_);
        return std::nullopt;
    }

    bool Bad(const std::string &what)
    {
        Fail(what);
        return false;
    }

    void SkipSpace()
    {
        while (p_ < t_.size())
        {
            const char c = t_[p_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++p_;
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '/')
            {
                while (p_ < t_.size() && t_[p_] != '\n')
                    ++p_;
            }
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '*')
            {
                const size_t close = t_.find("*/", p_ + 2);
                p_ = close == std::string_view::npos ? t_.size() : close + 2;
            }
            else
                break;
        }
    }

    static void AppendUtf8(std::string &out, unsigned cp)
    {
        if (cp < 0x80)
            out += static_cast<char>(cp);
        else if (cp < 0x800)
        {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool String(std::string &out)
    {
        ++p_; // opening quote
        while (p_ < t_.size())
        {
            const char c = t_[p_++];
            if (c == '"')
                return true;
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (p_ >= t_.size())
                break;
            const char e = t_[p_++];
            switch (e)
            {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u':
            {
                if (p_ + 4 > t_.size())
                    return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const char h = t_[p_++];
                    if (!std::isxdigit(static_cast<unsigned char>(h)))
                        return false;
                    cp = cp * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h))
                                                             ? h - '0'
                                                             : std::tolower(static_cast<unsigned char>(h)) - 'a' + 10);
                }
                AppendUtf8(out, cp); // surrogate pairs are not needed for the GUIDs we compare
                break;
            }
            default: out += e; break; // \" \\ \/
            }
        }
        return false;
    }

    bool Value(Node &node, int depth)
    {
        if (depth > 64)
            return Bad("nested too deeply");
        SkipSpace();
        if (p_ >= t_.size())
            return Bad("unexpected end");
        node.begin = p_;
        const char c = t_[p_];
        if (c == '{')
        {
            node.kind = Node::Kind::Object;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == '}')
                {
                    ++p_;
                    break;
                }
                if (p_ >= t_.size() || t_[p_] != '"')
                    return Bad("expected a key");
                std::string key;
                if (!String(key))
                    return Bad("bad string");
                SkipSpace();
                if (p_ >= t_.size() || t_[p_] != ':')
                    return Bad("expected ':'");
                ++p_;
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.members.emplace_back(std::move(key), std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_; // a trailing comma is allowed
                else if (p_ < t_.size() && t_[p_] == '}')
                    continue;
                else
                    return Bad("expected ',' or '}'");
            }
        }
        else if (c == '[')
        {
            node.kind = Node::Kind::Array;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ']')
                {
                    ++p_;
                    break;
                }
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.items.push_back(std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_;
                else if (p_ < t_.size() && t_[p_] == ']')
                    continue;
                else
                    return Bad("expected ',' or ']'");
            }
        }
        else if (c == '"')
        {
            node.kind = Node::Kind::String;
            if (!String(node.string))
                return Bad("bad string");
        }
        else
        {
            // number, true, false, null: up to the next delimiter
            while (p_ < t_.size() && std::string_view(",]} \t\r\n/").find(t_[p_]) == std::string_view::npos)
                ++p_;
            if (p_ == node.begin)
                return Bad("unexpected character");
        }
        node.end = p_;
        return true;
    }

    std::string_view t_;
    size_t p_ = 0;
    std::string error_;
};

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::wstring GetEnv(const wchar_t *name)
{
    const DWORD n = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (n <= 1)
        return {};
    std::wstring v(n, L'\0');
    v.resize(::GetEnvironmentVariableW(name, v.data(), n));
    return v;
}

// "profiles"."list", or the older "profiles" array; nullptr if there is none.
const Node *ProfileList(const Node &root)
{
    if (root.kind != Node::Kind::Object)
        return nullptr;
    const Node *profiles = root.Member("profiles");
    if (!profiles)
        return nullptr;
    const Node *list = profiles->kind == Node::Kind::Array ? profiles : profiles->Member("list");
    return list && list->kind == Node::Kind::Array ? list : nullptr;
}

// A JSON string literal. Names come from profiles.json and may hold any character.
std::string JsonString(std::string_view s)
{
    // Control characters escaped; invalid UTF-8 replaced instead of throwing.
    return nlohmann::json(std::string(s)).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// The file as it is on disk (BOM and line ends included), so it can be written back unchanged.
std::optional<std::string> ReadBytes(const std::filesystem::path &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

StubEdit AddFragmentStub(std::string_view settingsJson, std::string_view guid, std::string_view name)
{
    StubEdit r;
    Parser parser(settingsJson);
    const auto root = parser.ParseDocument();
    if (!root)
    {
        r.error = "not valid JSON (" + parser.Error() + ")";
        return r;
    }
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = ProfileList(*root);
    if (!list)
        return r; // no profile list to add to: leave the file alone
    const std::string wanted = Lower(std::string(guid));
    for (const auto &item : list->items)
    {
        if (item.kind != Node::Kind::Object)
            continue;
        const Node *g = item.Member("guid");
        if (g && g->kind == Node::Kind::String && Lower(g->string) == wanted)
            return r; // already there (maybe hidden by the user: keep it as it is)
    }

    // The same object Windows Terminal writes for a fragment profile.
    const std::string fields[] = {"\"guid\": " + JsonString(guid), "\"hidden\": false",
                                  "\"name\": " + JsonString(name), "\"source\": \"WinSSH\""};
    std::string stub;
    if (list->items.empty())
    {
        stub = "{";
        for (size_t i = 0; i < std::size(fields); ++i)
            stub += (i ? ", " : " ") + fields[i];
        r.text.insert(list->begin + 1, " " + stub + " } ");
    }
    else
    {
        // After the last item, with its indentation and the file's line ends.
        const Node &last = list->items.back();
        const std::string_view t = settingsJson;
        const size_t nlBefore = t.find_last_of('\n', last.begin);
        const size_t lineStart = nlBefore == std::string_view::npos ? 0 : nlBefore + 1;
        std::string indent(t.substr(lineStart, last.begin - lineStart));
        if (indent.find_first_not_of(" \t") != std::string::npos)
            indent = "    ";
        const std::string nl = t.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
        stub = "," + nl + indent + "{";
        for (size_t i = 0; i < std::size(fields); ++i)
            stub += nl + indent + "    " + fields[i] + (i + 1 < std::size(fields) ? "," : "");
        stub += nl + indent + "}";
        r.text.insert(last.end, stub);
    }
    r.added = true;
    return r;
}

StubRename RenameFragmentStubs(std::string_view settingsJson, const std::vector<FragmentEntry> &entries)
{
    StubRename r;
    Parser parser(settingsJson);
    const auto root = parser.ParseDocument();
    if (!root)
    {
        r.error = "not valid JSON (" + parser.Error() + ")";
        return r;
    }
    r.ok = true;
    r.text = std::string(settingsJson);
    const Node *list = ProfileList(*root);
    if (!list)
        return r;

    // Name strings to replace, in file order; replaced from the end so earlier offsets stay valid.
    std::vector<std::pair<const Node *, const std::string *>> edits;
    for (const auto &item : list->items)
    {
        if (item.kind != Node::Kind::Object)
            continue;
        const Node *source = item.Member("source");
        const Node *guid = item.Member("guid");
        const Node *name = item.Member("name");
        if (!source || source->kind != Node::Kind::String || source->string != "WinSSH" || !guid ||
            guid->kind != Node::Kind::String || !name || name->kind != Node::Kind::String)
            continue;
        const std::string g = Lower(guid->string);
        for (const auto &e : entries)
        {
            if (Lower(e.guid) == g)
            {
                if (name->string != e.name)
                {
                    edits.emplace_back(name, &e.name);
                    r.renamed.push_back(e.name);
                }
                break;
            }
        }
    }
    for (auto it = edits.rbegin(); it != edits.rend(); ++it)
        r.text.replace(it->first->begin, it->first->end - it->first->begin, JsonString(*it->second));
    return r;
}

bool StateRemembersProfile(std::string_view stateJson, std::string_view guid)
{
    Parser parser(stateJson);
    const auto root = parser.ParseDocument();
    if (!root || root->kind != Node::Kind::Object)
        return false;
    const Node *generated = root->Member("generatedProfiles");
    if (!generated || generated->kind != Node::Kind::Array)
        return false;
    const std::string wanted = Lower(std::string(guid));
    for (const auto &g : generated->items)
    {
        if (g.kind == Node::Kind::String && Lower(g.string) == wanted)
            return true;
    }
    return false;
}

std::vector<FragmentEntry> FragmentEntries(std::string_view fragmentJson)
{
    std::vector<FragmentEntry> out;
    const auto j = nlohmann::json::parse(fragmentJson, nullptr, false);
    if (!j.is_object() || !j.contains("profiles") || !j["profiles"].is_array())
        return out;
    for (const auto &p : j["profiles"])
    {
        if (!p.is_object() || !p.contains("guid") || !p["guid"].is_string())
            continue;
        FragmentEntry e;
        e.guid = p["guid"].get<std::string>();
        if (p.contains("name") && p["name"].is_string())
            e.name = p["name"].get<std::string>();
        out.push_back(std::move(e));
    }
    return out;
}

std::vector<FragmentEntry> NewEntries(const std::vector<FragmentEntry> &before, const std::vector<FragmentEntry> &now)
{
    std::vector<FragmentEntry> out;
    for (const auto &e : now)
    {
        const std::string g = Lower(e.guid);
        const bool known =
            std::any_of(before.begin(), before.end(), [&](const FragmentEntry &b) { return Lower(b.guid) == g; });
        if (!known)
            out.push_back(e);
    }
    return out;
}

std::vector<FragmentEntry> RenamedEntries(const std::vector<FragmentEntry> &before,
                                          const std::vector<FragmentEntry> &now)
{
    std::vector<FragmentEntry> out;
    for (const auto &e : now)
    {
        const std::string g = Lower(e.guid);
        const auto old =
            std::find_if(before.begin(), before.end(), [&](const FragmentEntry &b) { return Lower(b.guid) == g; });
        if (old != before.end() && old->name != e.name)
            out.push_back(e);
    }
    return out;
}

std::vector<std::filesystem::path> SettingsPaths()
{
    std::vector<std::filesystem::path> out;
    const std::wstring custom = GetEnv(L"WINSSH_WT_SETTINGS");
    if (!custom.empty())
    {
        out.emplace_back(custom);
        return out;
    }
    const std::filesystem::path local = GetEnv(L"LOCALAPPDATA");
    if (local.empty())
        return out;
    const std::filesystem::path candidates[] = {
        local / L"Packages" / L"Microsoft.WindowsTerminal_8wekyb3d8bbwe" / L"LocalState" / L"settings.json",
        local / L"Packages" / L"Microsoft.WindowsTerminalPreview_8wekyb3d8bbwe" / L"LocalState" / L"settings.json",
        local / L"Microsoft" / L"Windows Terminal" / L"settings.json", // unpackaged (portable, winget zip)
    };
    for (const auto &p : candidates)
    {
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec))
            out.push_back(p);
    }
    return out;
}

namespace
{

void AddUnique(std::vector<std::string> &to, std::vector<std::string> &from)
{
    for (auto &name : from)
    {
        if (std::find(to.begin(), to.end(), name) == to.end())
            to.push_back(std::move(name));
    }
}

} // namespace

StubUpdate UpdateTerminalStubs(const std::vector<FragmentEntry> &added, const std::vector<FragmentEntry> &renamed)
{
    StubUpdate result;
    if (added.empty() && renamed.empty())
        return result;
    auto addError = [&](const std::filesystem::path &path, const std::string &what) {
        if (!result.error.empty())
            result.error += "; ";
        result.error += util::WideToUtf8(path.wstring()) + ": " + what;
    };
    for (const auto &path : SettingsPaths())
    {
        const auto bytes = ReadBytes(path);
        if (!bytes)
        {
            std::error_code ec;
            if (std::filesystem::exists(path, ec))
                addError(path, "cannot read the file");
            continue; // no Terminal settings yet: Terminal writes its stubs with the current names
        }

        // Names first: a stub put back below already has the new name.
        const StubRename rename = RenameFragmentStubs(*bytes, renamed);
        if (!rename.ok)
        {
            addError(path, rename.error + "; it was not changed");
            continue;
        }
        std::string text = rename.text;
        std::vector<std::string> renamedHere = rename.renamed;

        std::vector<std::string> restoredHere;
        if (const auto state = ReadBytes(path.parent_path() / L"state.json"))
        {
            for (const auto &e : added)
            {
                if (!StateRemembersProfile(*state, e.guid))
                    continue; // new to Terminal: it adds the stub itself
                const StubEdit edit = AddFragmentStub(text, e.guid, e.name);
                if (edit.added)
                {
                    text = edit.text;
                    restoredHere.push_back(e.name);
                }
            }
        }
        if (renamedHere.empty() && restoredHere.empty())
            continue;

        std::filesystem::path backup = path;
        backup += L".winssh.bak";
        std::string error;
        if (!config::WriteTextFileAtomic(backup, *bytes, &error))
            addError(path, "cannot write the backup " + util::WideToUtf8(backup.wstring()) + ": " + error +
                               "; it was not changed");
        else if (!config::WriteTextFileAtomic(path, text, &error))
            addError(path, error);
        else
        {
            AddUnique(result.restored, restoredHere);
            AddUnique(result.renamed, renamedHere);
        }
    }
    return result;
}

} // namespace winssh::wt
