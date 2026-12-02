# Core library: everything except main(), so unit tests can link it.
add_library(winssh_core STATIC
    app/Bridge.cpp
    app/Bridge.h
    app/Connect.cpp
    app/Connect.h
    app/ConnectPlan.cpp
    app/ConnectPlan.h
    app/EscapeKeys.cpp
    app/EscapeKeys.h
    app/PickerFlow.cpp
    app/PickerFlow.h
    app/Reconnect.cpp
    app/Reconnect.h
    app/ProfileCommands.cpp
    app/ProfileCommands.h
    app/RulesCommands.cpp
    app/RulesCommands.h
    app/RulesSource.cpp
    app/RulesSource.h
    cli/CommandLine.cpp
    cli/CommandLine.h
    config/HighlightConfig.cpp
    config/HighlightConfig.h
    config/JsonFile.cpp
    config/JsonFile.h
    config/Profiles.cpp
    config/Profiles.h
    config/SshConfigImport.cpp
    config/SshConfigImport.h
    console/Console.cpp
    console/Console.h
    console/InputReader.cpp
    console/InputReader.h
    console/OutputWriter.cpp
    console/OutputWriter.h
    highlight/Highlighter.cpp
    highlight/Highlighter.h
    highlight/Rules.cpp
    highlight/Rules.h
    highlight/VtScanner.cpp
    highlight/VtScanner.h
    log/LogText.cpp
    log/LogText.h
    log/SessionLog.cpp
    log/SessionLog.h
    picker/PickerLoop.cpp
    picker/PickerLoop.h
    picker/PickerModel.cpp
    picker/PickerModel.h
    picker/PickerView.cpp
    picker/PickerView.h
    picker/ProfileDialog.cpp
    picker/ProfileDialog.h
    picker/ProfileForm.cpp
    picker/ProfileForm.h
    ssh/Auth.cpp
    ssh/Auth.h
    ssh/KnownHosts.cpp
    ssh/KnownHosts.h
    ssh/Session.cpp
    ssh/Session.h
    util/Base64.cpp
    util/Base64.h
    util/Paths.cpp
    util/Paths.h
    util/Utf8.cpp
    util/Utf8.h
    vault/PasswordVault.cpp
    vault/PasswordVault.h
    wt/Fragment.cpp
    wt/Fragment.h
    wt/TerminalSettings.cpp
    wt/TerminalSettings.h
)
target_include_directories(winssh_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_BINARY_DIR}/generated"
)
target_compile_definitions(winssh_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00   # Windows 10
    # Windows error texts (e.g. "cannot connect") in UTF-8, not the ANSI code page: that is UTF-8
    # only through the manifest on Windows 10 1903 and later, and the installer allows 1809.
    BOOST_SYSTEM_USE_UTF8
)
target_compile_options(winssh_core PUBLIC /W4 /permissive- /utf-8)
target_link_libraries(winssh_core PUBLIC Boost::boost libssh2::libssh2 PCRE2::8BIT nlohmann_json::nlohmann_json)
target_compile_definitions(winssh_core PRIVATE PCRE2_STATIC)

# Application
add_executable(WinSSH
    main.cpp
    resources/WinSSH.rc
    resources/WinSSH.manifest
    resources/resource.h
)
target_link_libraries(WinSSH PRIVATE winssh_core)
set_target_properties(WinSSH PROPERTIES OUTPUT_NAME "WinSSH")
