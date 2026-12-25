// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// In-process replacement for libutil's Socket.cpp + SocketSet.cpp: only "localhost" inside this program.
#include "Socket.h"
#include "SocketSet.h"
#include "s25util/Log.h"
#include <cerrno>
#include <cstring>
#include <utility>
#include <vector>

namespace {
struct End
{
    bool used = false, listening = false, peerGone = false;
    int peer = -1;
    unsigned short port = 0;
    std::vector<int> pending; // listener: server ends that wait for accept()
    std::vector<char> rx;     // rx[head..] = waiting bytes
    size_t head = 0;
    size_t avail() const { return rx.size() - head; }
};
constexpr int NUM_ENDS = 8;
End ends[NUM_ENDS];
End* get(int s) { return (s >= 0 && s < NUM_ENDS && ends[s].used) ? &ends[s] : nullptr; }
int alloc()
{
    for(int i = 0; i < NUM_ENDS; ++i)
        if(!ends[i].used)
        {
            ends[i] = End{};
            ends[i].used = true;
            return i;
        }
    errno = EMFILE;
    return -1;
}
void release(int s)
{
    End* e = get(s);
    if(!e)
        return;
    for(int p : e->pending)
        release(p);
    if(End* p = get(e->peer))
    {
        p->peerGone = true;
        p->peer = -1;
    }
    ends[s] = End{};
}
} // namespace

ResolvedAddr::ResolvedAddr(const HostAddr&, bool) : lookup(false), addr(nullptr) {}
ResolvedAddr::~ResolvedAddr() = default;
PeerAddr::PeerAddr(unsigned short) {}
std::string PeerAddr::getIp() const { return "127.0.0.1"; }
sockaddr* PeerAddr::getAddr() { return &addr.sa; }
const sockaddr* PeerAddr::getAddr() const { return &addr.sa; }

Socket::Socket() : socket_(INVALID_SOCKET), refCount_(nullptr), status_(Status::Invalid), isBroadcast_(false), upnpPort_(0) {}
Socket::Socket(const SOCKET so, Status st) : socket_(so), refCount_(new int32_t(1)), status_(st), isBroadcast_(false), upnpPort_(0) {}
Socket::Socket(const Socket& so) : socket_(so.socket_), refCount_(so.refCount_), status_(so.status_), isBroadcast_(so.isBroadcast_), upnpPort_(0)
{
    if(refCount_)
        ++*refCount_;
}
Socket::Socket(Socket&& so) noexcept
    : socket_(std::exchange(so.socket_, INVALID_SOCKET)), refCount_(std::exchange(so.refCount_, nullptr)),
      status_(std::exchange(so.status_, Status::Invalid)), isBroadcast_(so.isBroadcast_), upnpPort_(0)
{}
Socket::~Socket() { close(); }
Socket& Socket::operator=(Socket rhs)
{
    swap(*this, rhs);
    return *this;
}
void Socket::set(const SOCKET s, Status st)
{
    socket_ = s;
    status_ = st;
}
bool Socket::initialize() { return true; }
void Socket::shutdown() {}
bool Socket::create(int, bool asUDPBroadcast)
{
    close();
    if(asUDPBroadcast) // no LAN search
        return false;
    const int s = alloc();
    if(s < 0)
        return false;
    set(s, Status::Valid);
    refCount_ = new int32_t(1);
    return true;
}
void Socket::close()
{
    if(!refCount_)
        return;
    if(--*refCount_ <= 0)
    {
        release(socket_);
        delete refCount_;
    }
    set(INVALID_SOCKET, Status::Invalid);
    refCount_ = nullptr;
}
bool Socket::bind(unsigned short port, bool) const
{
    for(const End& e : ends)
        if(e.used && e.listening && e.port == port)
        {
            errno = EADDRINUSE;
            return false;
        }
    get(socket_)->port = port;
    return true;
}
bool Socket::listen(unsigned short port, bool, bool)
{
    if(!create() || !bind(port, false))
        return false;
    get(socket_)->listening = true;
    status_ = Status::Listen;
    return true;
}
Socket Socket::accept()
{
    End* e = get(socket_);
    if(status_ != Status::Listen || !e || e->pending.empty())
        return Socket();
    const int s = e->pending.front();
    e->pending.erase(e->pending.begin());
    return Socket(s, Status::Connected);
}
std::vector<HostAddr> Socket::hostToIp(const std::string&, unsigned, bool, bool) { return {}; }
void Socket::sleep(unsigned) {}
bool Socket::connect(const std::string& hostname, const unsigned short port, bool, const ProxySettings&)
{
    if(hostname == "localhost")
        for(End& l : ends)
            if(l.used && l.listening && l.port == port)
            {
                if(!create())
                    return false;
                const int srv = alloc();
                if(srv < 0)
                    return false;
                ends[srv].peer = socket_;
                ends[socket_].peer = srv;
                l.pending.push_back(srv);
                status_ = Status::Connected;
                return true;
            }
    LOG.write("No network in this build: %s:%d\n") % hostname % port;
    return false;
}
int Socket::recv(void* buffer, const int length, bool block) const
{
    End* e = get(socket_);
    if(!e)
        return -1;
    const size_t n = std::min<size_t>(length, e->avail());
    if(n == 0)
        return e->peerGone ? 0 : -1;
    std::memcpy(buffer, e->rx.data() + e->head, n);
    if(block) // else: only a look
    {
        e->head += n;
        if(e->head == e->rx.size())
        {
            e->rx.clear(); // keeps the capacity
            e->head = 0;
        }
    }
    return static_cast<int>(n);
}
int Socket::recv(void*, int, PeerAddr&) const { return -1; }
int Socket::send(const void* const buffer, const int length) const
{
    End* e = get(socket_);
    End* p = e ? get(e->peer) : nullptr;
    if(!p)
        return -1;
    const char* c = static_cast<const char*>(buffer);
    p->rx.insert(p->rx.end(), c, c + length);
    return length;
}
int Socket::send(const void*, int, const PeerAddr&) const { return -1; }
bool Socket::setSockOpt(int, const void*, int, int) const { return true; }
bool Socket::operator>(const Socket& s) const { return socket_ > s.socket_; }
int Socket::bytesWaiting() const
{
    unsigned n;
    return bytesWaiting(&n) ? -1 : static_cast<int>(n);
}
int Socket::bytesWaiting(unsigned* received) const
{
    const End* e = get(socket_);
    if(!e)
        return SOCKET_ERROR;
    *received = static_cast<unsigned>(e->avail());
    return 0;
}
std::string Socket::getPeerIP() const { return "127.0.0.1"; }
std::string Socket::getSockIP() const { return "127.0.0.1"; }
SOCKET Socket::getSocket() const { return socket_; }
std::string Socket::ipToString(const sockaddr*) { return "127.0.0.1"; }

SocketSet::SocketSet() { clear(); }
void SocketSet::clear()
{
    FD_ZERO(&set);
    highest = INVALID_SOCKET;
}
void SocketSet::add(const Socket& sock)
{
    const SOCKET s = sock.getSocket();
    if(s == INVALID_SOCKET)
        return;
    FD_SET(s, &set);
    highest = std::max(highest, s);
}
int SocketSet::select(unsigned, int which)
{
    if(highest == INVALID_SOCKET)
        return SOCKET_ERROR;
    int n = 0;
    for(int s = 0; s <= highest; ++s)
    {
        if(!FD_ISSET(s, &set))
            continue;
        const End* e = get(s);
        const bool ready = e && (which == 0 ? (e->avail() || e->peerGone || !e->pending.empty()) : which == 1);
        if(ready)
            ++n;
        else
            FD_CLR(s, &set);
    }
    return n;
}
bool SocketSet::inSet(const Socket& sock)
{
    const SOCKET s = sock.getSocket();
    return s != INVALID_SOCKET && FD_ISSET(s, &set) != 0;
}
