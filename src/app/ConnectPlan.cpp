#include "app/ConnectPlan.h"

#include "util/Paths.h"

namespace winssh::app
{

ConnectPlan ResolveConnect(const cli::Options &o, const std::vector<config::Profile> &profiles)
{
    ConnectPlan plan;
    const config::Profile *p = o.destinationMayBeProfile ? config::FindProfile(profiles, o.destination) : nullptr;
    if (p)
    {
        plan.profileId = p->id;
        plan.displayName = p->name.empty() ? p->id : p->name;
        plan.host = p->host;
        plan.port = p->port;
        plan.user = p->user;
        plan.identityFile = p->identityFile;
        if (!p->highlight.empty())
            plan.highlightSets = p->highlight;
        plan.keepAliveSec = p->keepAliveSec;
        plan.hostKeyPolicy = p->hostKeyPolicy;
        plan.legacyAlgorithms = p->legacyAlgorithms;
        plan.auth = p->auth;
        plan.savePassword = p->savePassword;
        plan.reconnect = p->autoReconnect;
        plan.logEnabled = p->logEnabled;
        plan.logTimestamps = p->logTimestamps;
        plan.screenTimestamps = p->screenTimestamps;
        plan.onConnect = p->onConnect;
    }
    else
    {
        plan.host = o.host;
        plan.port = o.port;
        plan.user = o.user;
    }

    // Explicit flags win over profile values.
    if (o.userFlag)
        plan.user = *o.userFlag;
    if (o.portFlag)
        plan.port = *o.portFlag;
    if (!o.identityFile.empty())
        plan.identityFile = o.identityFile;
    if (o.highlightSetsGiven)
        plan.highlightSets = o.highlightSets;
    if (o.keepAliveSec)
        plan.keepAliveSec = *o.keepAliveSec;
    if (o.hostKeyPolicy)
        plan.hostKeyPolicy = config::ParseHostKeyPolicy(*o.hostKeyPolicy).value_or(config::HostKeyPolicy::Strict);
    if (o.legacyAlgorithms)
        plan.legacyAlgorithms = true;
    if (o.auth)
        plan.auth = config::ParseAuthMode(*o.auth).value_or(config::AuthMode::Key);
    if (o.reconnect)
        plan.reconnect = *o.reconnect;
    if (o.log)
        plan.logEnabled = *o.log;
    if (o.screenTimestamps)
        plan.screenTimestamps = true;
    if (o.logNoTimestamps)
        plan.logTimestamps = false;
    if (!o.onConnect.empty())
        plan.onConnect = o.onConnect; // replaces the profile's commands
    if (o.noOnConnect)
        plan.onConnect.clear();
    // A dead connection (device rebooted without closing TCP) is only noticed when something is
    // sent; keepalives make that happen. Explicit --keepalive 0 is respected.
    if (plan.reconnect && plan.keepAliveSec == 0 && !o.keepAliveSec)
        plan.keepAliveSec = kReconnectKeepAliveSec;
    plan.highlight = o.highlight;
    plan.identityFile = util::ExpandHome(plan.identityFile);
    if (plan.displayName.empty())
        plan.displayName = (plan.user.empty() ? "" : plan.user + "@") + plan.host;
    return plan;
}

config::Profile ProfileFromOptions(const cli::Options &o, const config::Profile *existing)
{
    config::Profile p = existing ? *existing : config::Profile{};
    p.id = existing ? existing->id : o.profileId;
    if (p.name.empty())
        p.name = p.id;
    p.host = o.host;
    p.port = o.port;
    if (o.userFlag || !o.user.empty() || !existing)
        p.user = o.user;
    if (!o.identityFile.empty())
        p.identityFile = o.identityFile;
    if (o.highlightSetsGiven)
        p.highlight = o.highlightSets;
    if (o.keepAliveSec)
        p.keepAliveSec = *o.keepAliveSec;
    if (o.hostKeyPolicy)
        p.hostKeyPolicy = config::ParseHostKeyPolicy(*o.hostKeyPolicy).value_or(config::HostKeyPolicy::Strict);
    if (o.legacyAlgorithms)
        p.legacyAlgorithms = true;
    if (o.auth)
        p.auth = config::ParseAuthMode(*o.auth).value_or(config::AuthMode::Key);
    if (o.savePassword)
        p.savePassword = true;
    if (o.reconnect)
        p.autoReconnect = *o.reconnect;
    if (o.log)
        p.logEnabled = *o.log;
    if (o.screenTimestamps)
        p.screenTimestamps = true;
    if (o.logNoTimestamps)
        p.logTimestamps = false;
    if (!o.onConnect.empty())
        p.onConnect = o.onConnect;
    if (o.noOnConnect)
        p.onConnect.clear();
    return p;
}

std::string OnConnectInput(const std::vector<std::string> &commands)
{
    std::string input;
    for (const std::string &c : commands)
        if (!c.empty())
            input += c + "\r";
    return input;
}

} // namespace winssh::app
