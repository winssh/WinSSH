// Turns terminal output into plain text lines for a session log file.
#pragma once

#include "highlight/VtScanner.h"

#include <functional>
#include <string>
#include <string_view>

namespace winssh::log
{

// Local time as "HH:MM:SS.mmm".
std::string NowTimeText();

// Collects server output into lines of plain text:
// - escape sequences (colors, cursor moves, titles) are dropped
// - "\r\n" ends a line; a lone "\r" followed by text starts the line again (progress bars keep only
//   their last state); backspace removes the last character
// - while a full-screen app is open (alternate screen) nothing is logged; one marker line notes it
// - with timestamps, each line starts with "[HH:MM:SS.mmm] " (the time its first text arrived)
// - a line longer than kMaxLine bytes (binary data, output that never sends a line end) is
//   written in pieces of that size, so memory stays bounded and the file keeps growing
// Lines end with "\r\n" (Windows text file).
class LineAssembler
{
public:
    using Clock = std::function<std::string()>;
    static constexpr size_t kMaxLine = 16 * 1024;

    explicit LineAssembler(bool timestamps, Clock clock = NowTimeText);

    // Returns the completed lines (may be empty); an unfinished line is kept for later.
    std::string Feed(std::string_view bytes);
    // Returns the unfinished line, if any, as a complete line.
    std::string Flush();
    // A line of our own (e.g. "--- reconnected ---"), after flushing the current line.
    std::string Marker(std::string_view text);

    void SetTimestamps(bool on) { timestamps_ = on; }

private:
    void OnText(std::string_view text);
    void OnControl(std::string_view seq, highlight::ControlKind kind);
    void EndLine();

    bool timestamps_;
    Clock clock_;
    highlight::VtScanner scanner_;
    std::string out_;
    std::string line_;
    std::string lineTime_;
    bool crPending_ = false;
    bool altScreen_ = false;
};

} // namespace winssh::log
