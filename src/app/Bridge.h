// Moves bytes between the console and an SSH channel until the channel ends.
#pragma once

#include "app/EscapeKeys.h"
#include "console/Console.h"
#include "log/SessionLog.h"

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>

#include <optional>
#include <string>

typedef struct _LIBSSH2_CHANNEL LIBSSH2_CHANNEL;

namespace winssh::console
{
class InputReader;
class OutputWriter;
} // namespace winssh::console

namespace winssh::highlight
{
class Highlighter;
}

namespace winssh::ssh
{
class Session;
}

namespace winssh::app
{
class RulesSource;
}

namespace winssh::app
{

class Bridge
{
public:
    // `highlighter` may be null (no highlighting). `rules`, if set, is checked every second and the
    // highlighter is updated when the rules file changes. `info` is shown by the Ctrl+] i command.
    Bridge(boost::asio::io_context &io, ssh::Session &session, LIBSSH2_CHANNEL *channel,
           console::OutputWriter &output, highlight::Highlighter *highlighter, RulesSource *rules,
           std::string info);

    // Runs the event loop. Returns true when the session ended normally (remote EOF, or the user
    // chose Ctrl+] x), false when the connection failed (see Error()). Switches the session to
    // non-blocking mode while running and back to blocking mode before returning.
    bool Run(console::InputReader &input);

    const std::string &Error() const { return error_; }
    bool UserExited() const { return userExit_; }
    // The user pressed Ctrl+] r: drop this connection and connect again.
    bool ReconnectRequested() const { return reconnectRequested_; }
    // True while the remote side is in the alternate screen (vim, less, htop), also without highlighting.
    bool InAltScreen() const;

    // Session log (Ctrl+] l) and on-screen timestamps (Ctrl+] t), owned by the caller so they live
    // across reconnects. Without SetTimestamper the bridge uses its own (off).
    void SetSessionLog(log::SessionLog *sessionLog) { log_ = sessionLog; }
    void SetTimestamper(log::ScreenTimestamper *stamper) { stamper_ = stamper ? stamper : &ownStamper_; }

    // Sends an SSH keepalive every `seconds` (0 = off). Call before Run().
    void SetKeepAlive(int seconds) { keepAliveSec_ = seconds; }

    // Typed into the shell once it is ready: when the server has been quiet for kOnConnectQuiet
    // after sending something (the prompt), at the latest kOnConnectMaxWait after Run() starts.
    void SetOnConnect(std::string input) { onConnect_ = std::move(input); }
    static constexpr std::chrono::milliseconds kOnConnectQuiet{300};
    static constexpr std::chrono::milliseconds kOnConnectMaxWait{3000};

    // Time to wait for more output before showing a held-back partial line.
    static constexpr std::chrono::milliseconds kFlushDelay{10};
    // How often the rules file is checked for changes.
    static constexpr std::chrono::milliseconds kRulesCheckInterval{1000};

private:
    void Pump();
    void ArmWaits();
    void Finish(bool ok, std::string error);
    void OnKeys(const std::string &keys);
    void Execute(Command command);
    void WriteRemote(std::string_view bytes);
    void WriteLocal(const std::string &text);
    void FlushHighlighter();
    void ToggleLog();
    void ScheduleRulesCheck();
    void ScheduleKeepAlive(int seconds);
    void ReloadRules();
    void ArmOnConnect(std::chrono::steady_clock::time_point when);

    boost::asio::io_context &io_;
    ssh::Session &session_;
    LIBSSH2_CHANNEL *channel_;
    console::OutputWriter &output_;
    highlight::Highlighter *highlighter_;
    // Last step before the screen: timestamps (when on); also tracks the alternate screen.
    log::ScreenTimestamper ownStamper_;
    log::ScreenTimestamper *stamper_ = &ownStamper_;
    log::SessionLog *log_ = nullptr;
    RulesSource *rules_;
    std::string info_;
    EscapeKeys escape_;
    boost::asio::steady_timer flushTimer_;
    boost::asio::steady_timer rulesTimer_;
    boost::asio::steady_timer keepAliveTimer_;
    int keepAliveSec_ = 0;
    std::string onConnect_; // not sent yet
    boost::asio::steady_timer onConnectTimer_;
    std::chrono::steady_clock::time_point onConnectDeadline_;
    std::optional<boost::asio::executor_work_guard<boost::asio::io_context::executor_type>> work_;

    std::string pendingInput_;
    std::optional<console::Size> pendingResize_;
    bool readWait_ = false;
    bool writeWait_ = false;
    bool done_ = false;
    bool ok_ = false;
    bool userExit_ = false;
    bool reconnectRequested_ = false;
    std::string error_;
};

} // namespace winssh::app
