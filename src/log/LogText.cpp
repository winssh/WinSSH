#include "log/LogText.h"

#include <chrono>
#include <ctime>
#include <cstdio>

namespace winssh::log
{

std::string NowTimeText()
{
    using namespace std::chrono;
    const auto now = system_clock::now();
    const std::time_t t = system_clock::to_time_t(now);
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm local{};
    localtime_s(&local, &t);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d", local.tm_hour, local.tm_min, local.tm_sec,
                  static_cast<int>(ms));
    return buf;
}

LineAssembler::LineAssembler(bool timestamps, Clock clock)
    : timestamps_(timestamps), clock_(std::move(clock)),
      scanner_([this](std::string_view t) { OnText(t); },
               [this](std::string_view s, highlight::ControlKind k) { OnControl(s, k); })
{
}

std::string LineAssembler::Feed(std::string_view bytes)
{
    scanner_.Feed(bytes);
    std::string result;
    result.swap(out_);
    return result;
}

std::string LineAssembler::Flush()
{
    if (!line_.empty())
        EndLine();
    std::string result;
    result.swap(out_);
    return result;
}

std::string LineAssembler::Marker(std::string_view text)
{
    if (!line_.empty())
        EndLine();
    out_ += (timestamps_ ? "[" + clock_() + "] " : std::string()) + std::string(text) + "\r\n";
    std::string result;
    result.swap(out_);
    return result;
}

void LineAssembler::EndLine()
{
    std::string time = lineTime_.empty() ? clock_() : lineTime_;
    out_ += (timestamps_ ? "[" + time + "] " : std::string()) + line_ + "\r\n";
    line_.clear();
    lineTime_.clear();
}

void LineAssembler::OnText(std::string_view text)
{
    if (altScreen_)
        return;
    if (crPending_)
    {
        line_.clear(); // "\r" then text: the line is redrawn (progress, shell redraw)
        crPending_ = false;
    }
    while (!text.empty())
    {
        if (lineTime_.empty())
            lineTime_ = clock_();
        const size_t room = kMaxLine - line_.size();
        if (text.size() < room)
        {
            line_.append(text);
            return;
        }
        // Do not cut a UTF-8 character in two.
        size_t take = room;
        while (take > 0 && take < text.size() && (static_cast<unsigned char>(text[take]) & 0xC0) == 0x80)
            --take;
        if (take == 0)
            take = room;
        line_.append(text.substr(0, take));
        text.remove_prefix(take);
        EndLine();
    }
}

void LineAssembler::OnControl(std::string_view seq, highlight::ControlKind kind)
{
    using highlight::ControlKind;
    if (kind == ControlKind::AltScreenOn)
    {
        if (!altScreen_)
        {
            if (!line_.empty())
                EndLine();
            out_ += (timestamps_ ? "[" + clock_() + "] " : std::string()) +
                    "--- full-screen app opened (not logged) ---\r\n";
        }
        altScreen_ = true;
        return;
    }
    if (kind == ControlKind::AltScreenOff)
    {
        if (altScreen_)
            out_ += (timestamps_ ? "[" + clock_() + "] " : std::string()) + "--- full-screen app closed ---\r\n";
        altScreen_ = false;
        crPending_ = false;
        line_.clear();
        lineTime_.clear();
        return;
    }
    if (altScreen_ || seq.size() != 1)
        return; // escape sequences (colors, cursor moves, titles) are not text
    switch (seq[0])
    {
    case '\n':
        crPending_ = false;
        EndLine();
        break;
    case '\r':
        crPending_ = true;
        break;
    case '\b':
        if (!line_.empty())
        {
            // Remove one UTF-8 character.
            size_t n = line_.size() - 1;
            while (n > 0 && (static_cast<unsigned char>(line_[n]) & 0xC0) == 0x80)
                --n;
            line_.erase(n);
        }
        break;
    default:
        break; // other control characters (bell, ...) are not logged
    }
}

} // namespace winssh::log
