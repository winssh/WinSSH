// One SSH connection: TCP socket + libssh2 session.
#pragma once

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>

#include <chrono>
#include <stdexcept>
#include <string>

typedef struct _LIBSSH2_SESSION LIBSSH2_SESSION;

namespace winssh::ssh
{

class Error : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Host-key algorithms in the order we offer them: ed25519 first (OpenSSH's choice, so existing
// known_hosts entries match), then ECDSA and RSA-SHA2. Legacy ssh-rsa / ssh-dss (SHA-1) only
// when `legacy` is set (old switches and routers).
std::string HostKeyPreference(LIBSSH2_SESSION *session, bool legacy = false);

// What a peek at the socket shows after libssh2 reported an error.
enum class SocketState
{
    Open,   // nothing wrong seen (no data waiting)
    Closed, // the server closed the connection (EOF)
    Failed, // the socket has an error, e.g. a reset
};

// The reason shown when an open connection fails with libssh2 error `rc`. For socket errors
// libssh2's message ("transport read") says nothing useful, so the socket's state decides.
std::string DescribeDrop(int rc, const std::string &libssh2Message, SocketState state, const std::string &socketError);

class Session
{
public:
    explicit Session(boost::asio::io_context &io);
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    // TCP connect (all resolved addresses) with a timeout. Throws Error.
    void Connect(const std::string &host, int port, std::chrono::seconds timeout);
    // SSH handshake in blocking mode. `legacyAlgorithms` also offers SHA-1 host keys and key
    // exchange and CBC ciphers for old devices. Throws Error.
    void Handshake(bool legacyAlgorithms = false);

    LIBSSH2_SESSION *Raw() const { return session_; }
    boost::asio::ip::tcp::socket &Socket() { return socket_; }

    // "ssh-ed25519" etc. and "SHA256:..." for the server's host key (after Handshake).
    std::string HostKeyType() const;
    std::string HostKeyFingerprint() const;
    std::string RemoteBanner() const;

    // libssh2's last error message for this session.
    std::string LastError() const;
    // A readable reason for a libssh2 call on an open connection that failed with `rc`:
    // "the server closed the connection", the socket's error, or libssh2's message.
    std::string DropReason(int rc);

    // Tell the server we are leaving and close the socket.
    void Disconnect(const char *reason);

    // Timeout of blocking libssh2 calls (handshake, auth, channel close). The default is
    // kBlockingTimeout; shorten it before tearing down a connection that may be hung.
    void SetBlockingTimeout(std::chrono::milliseconds timeout);
    static constexpr std::chrono::milliseconds kBlockingTimeout{30000};

private:
    boost::asio::io_context &io_;
    boost::asio::ip::tcp::socket socket_;
    LIBSSH2_SESSION *session_ = nullptr;
};

} // namespace winssh::ssh
