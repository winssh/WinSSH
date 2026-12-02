# WinSSH

![WinSSH icon](assets/icons/WinSSH.png)

**SSH terminal for Windows, built to run as a Windows Terminal tab, with keyword highlighting you can configure.**

![WinSSH demo: open it from the Windows Terminal menu, edit a profile, connect and see highlighted output](docs/images/winssh-demo.gif)

Interactive SSH sessions, keyword highlighting with custom rules, profiles, a connection picker,
Windows Terminal integration, an installer, automatic reconnect, session logs and commands typed
after connecting. See [docs/PLAN.md](https://github.com/winssh/WinSSH/blob/main/docs/PLAN.md) for
goals, design and milestones.

## Usage

```text
winssh                          Connection picker (profiles, recent, quick connect)
winssh [options] [user@]host[:port]
winssh [options] <profile>

  -p <port>               Port (default 22)
  -l <user>               User name
  -i <keyfile>            Private key file
  --highlight <sets>      Highlight rule sets, comma separated (default: default)
  --no-highlight          Turn off keyword highlighting
  --keepalive <sec>       Send a keepalive every <sec> seconds (0 = off)
  --host-key-policy <p>   strict (default), accept-new, or warn-on-change
  --auth <mode>           key (default) or password (skip keys and the agent)
  --legacy-algorithms     Also offer ssh-rsa/ssh-dss, SHA-1 kex, CBC (old devices)
  --reconnect             Reconnect when the connection drops (device reboot); --no-reconnect
  --log                   Log the session to %LOCALAPPDATA%\WinSSH\logs; --no-log
  --log-no-timestamps     Leave out the time on each log file line (on by default)
  --timestamps            Show the time at the start of each line on screen (off by default)
  --on-connect <command>  Type a command after connecting and after each reconnect (repeatable);
                          --no-on-connect skips the profile's commands
  -V, --version           Show version
  -h, --help              Show this help
```

Run `winssh --help` for all options (profiles, rules, Windows Terminal).

### Profiles

```powershell
winssh --save cb2-lab --keepalive 30 root@10.0.0.108                # save
winssh cb2-lab                                                       # connect
winssh --list                                                        # profiles and recent connections
winssh --import-ssh-config                                           # from ~/.ssh/config
```

Passwords can be saved in Windows Credential Manager (`--save-password`), never in a file.

Run `winssh` with no destination for the **picker**: type to filter, `Enter` to connect, or type
`user@host` and press `Enter`. `Ctrl+N` / `Ctrl+E` open a profile dialog, `Delete` removes a profile.
See [docs/profiles.md](docs/profiles.md).

### In a session

Press `Ctrl+]`, then one of these keys, with or without `Ctrl` (`Ctrl+]` `i` and `Ctrl+]` `Ctrl+I`
both show the info):

| Key | Action |
|---|---|
| `h` or `?` | Help |
| `f` | Toggle keyword highlighting |
| `i` | Connection info (server, host key, cipher, auth, reconnect, log) |
| `r` | Reconnect now |
| `l` | Session log to a file on/off |
| `t` | Timestamps on screen on/off |
| `x` | Disconnect and exit |
| `Ctrl+]` | Send `Ctrl+]` to the server |

### Highlighting

Output is scanned for keywords and colored without touching the server's own escape sequences
or colors. Highlighting pauses while a full-screen app (vim, less, htop) is open. Default rules
(case-insensitive, whole words):

| Color | Matches |
|---|---|
| Red | `error`, `failed`, `no`, `down`, `disabled`, `unknown`, `fault`, `shutdown`, `disconnected`, `denied`, `refused`, `problem`, `failure` |
| Green | `enabled`, `connected`, `up`, `yes`, `ok`, `success` |
| Yellow | IPv4 addresses, MAC addresses, `localhost`, `vlan` |
| Cyan | `ip address`, `show`, `interface`, `route`, `spanning-tree` |

### Custom rules

Put your own rule sets in `%APPDATA%\WinSSH\highlight.json`; WinSSH reloads the file while a
session is open. See [docs/highlight-rules.md](docs/highlight-rules.md).

```powershell
winssh --init-rules                  # create a commented starter file
winssh --check-rules                 # validate it and preview the colors
winssh --highlight default,journal root@10.0.0.108   # 'journal' is in the starter file
```

## Install

From the [Releases](https://github.com/winssh/WinSSH/releases) page:

- **Installer** `WinSSH-setup-<version>.exe`: per-user, no admin rights. Optionally adds `winssh`
  to your PATH and adds WinSSH (and one entry per profile) to the Windows Terminal menu.
- **Portable** `WinSSH-portable-<version>.zip`: unzip and run `WinSSH.exe`. To add it to Windows
  Terminal, run `WinSSH.exe --wt-install` once (again after moving the exe).

Uninstalling keeps your profiles, rules and history (`%APPDATA%\WinSSH`), session logs
(`%LOCALAPPDATA%\WinSSH\logs`) and saved passwords (Windows Credential Manager).

### Windows Terminal

```powershell
winssh --wt-install      # "WinSSH" (picker) + "WinSSH: <profile>" for each profile
winssh --wt-uninstall
```

Open a new Windows Terminal window to see the entries. After `--wt-install`, the entries follow
your profiles automatically (add, rename, delete). WinSSH writes a
[JSON fragment](https://learn.microsoft.com/windows/terminal/json-fragment-extensions). Set
`"wtTab": { "color": "#2d7d46" }` in a profile to color its tab.

Windows Terminal remembers every fragment entry it has seen. If a profile id comes back after it
was deleted (added again, imported, or another profile renamed to it), Terminal would take the
entry as deleted by you and hide it. Only then WinSSH adds the small entry Terminal itself keeps
for it to `settings.json` (a copy of the file is saved as `settings.json.winssh.bak` first); the
rest of the file is left as it is. An entry you delete in Terminal's settings stays deleted.

Terminal also keeps the name an entry had when it first saw it. So when you change a profile's
name, WinSSH sets the new name in that entry too. A name you give an entry in Terminal's settings
stays until you change the WinSSH profile's name.

If an entry is still missing from the menu or has an old name, run `winssh --wt-uninstall` and then
`winssh --wt-install`.

> **Note:** after uninstalling (or `--wt-uninstall`, or deleting a profile), the WinSSH entries can stay
> in the taskbar jump list (right-click on Windows Terminal), even after a reboot. Open Windows
> Terminal's Settings and click **Save** without changing anything; that removes them.

## Development

### Prerequisites

- **Visual Studio 2022 or newer** with the "Desktop development with C++" workload
- **CMake** 3.21 or newer on `PATH`
- **vcpkg**, with the `VCPKG_ROOT` environment variable set to its folder

### Build and test

```powershell
cmake --preset default          # first run builds dependencies with vcpkg (~15 min)
cmake --build --preset release
ctest --preset release
.\build\Release\WinSSH.exe --version
```

The build uses the `x64-windows-static` vcpkg triplet and the static MSVC runtime,
so `WinSSH.exe` runs without extra DLLs. Local builds report version `0.0.0-dev`.

### Release

Merge `develop` into `main`, then tag `main`; the release workflow builds, tests and publishes
the installer, the portable zip and `SHA256SUMS.txt`. The version comes from the tag.

`scripts\tag.ps1` picks the next tag from the [Conventional Commits](https://www.conventionalcommits.org)
since the last release (`feat:` → minor, otherwise patch; `!` / `BREAKING CHANGE` → major) and checks that the commit is on `main` and its CI is green:

```powershell
.\scripts\tag.ps1 -DryRun          # show the tag that would be created, and why
.\scripts\tag.ps1 -Rc -Push        # next release candidate, e.g. v1.1.0-rc1, rc2, ...
.\scripts\tag.ps1 -Push            # the release itself, e.g. v1.1.0
.\scripts\tag.ps1 -Bump major -Push / -Version 1.0.0 -Push   # choose the version yourself
```

Without `-Push` the tag is only created locally. The same is available on GitHub: Actions →
**Tag release** → Run workflow (dry run by default); it creates the tag and runs the release.

To package locally (needs Inno Setup 6):

```powershell
cmake --preset default "-DWINSSH_VERSION=1.1.0-rc1"   # quotes needed in PowerShell
cmake --build --preset release
.\scripts\package.ps1 -Version 1.1.0-rc1          # -> build\dist
```

`WINSSH_VERSION` is a CMake cache variable: reconfigure with `"-DWINSSH_VERSION=0.0.0-dev"` afterwards.

### Layout

```text
src/
  main.cpp          entry point
  app/              session flow (connect, host key, auth, shell) and the console <-> channel bridge
  cli/              command-line parsing
  config/           settings files (highlight.json, profiles.json, history.json), ~/.ssh/config import
  console/          console modes, raw input thread, UTF-8 safe output, prompts
  highlight/        VT scanner, PCRE2 rule engine, highlighter
  picker/           connection picker (TUI) and the Win32 profile dialog
  ssh/              libssh2 session, known_hosts, authentication
  log/              session log files and on-screen timestamps
  util/             small helpers (UTF-8, base64, paths)
  vault/            saved passwords in Windows Credential Manager
  wt/               Windows Terminal fragment (profiles in the WT menu)
  resources/        icon, version info, application manifest
tests/              Catch2 unit tests (run with CTest)
tests/e2e/          end-to-end scripts against a real SSH host
tools/conpty-run/   test driver: runs WinSSH in a pseudo console and checks its output
cmake/              Version.h template
installer/          Inno Setup script
scripts/            packaging (portable zip + installer) and release tagging
spike/              throwaway M0/M2 experiments (not part of the build)
docs/PLAN.md        plan, decisions, milestones
```

### End-to-end tests

Needs a host that accepts your SSH key or agent and is already in `known_hosts`:

```powershell
.\tests\e2e\run.ps1 -Target user@host
.\tests\e2e\run.ps1 -Target user@host -Script tests\e2e\custom-rules.txt -ConfigFixture tests\e2e\rules\custom.json
```

Tests use their own settings folder (`build\e2e-config`), so your own `highlight.json` does not affect them.
Scripts can use `${TARGET}` and `${HOST}`, filled in from `-Target`, so they work after a device's address changes.

## License

MIT. See [LICENSE](LICENSE).
