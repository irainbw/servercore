#include "Socket.h"

#include "InetAddress.h"

#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>

Socket::~Socket() { ::close(sockfd_); }

void Socket::bindAddress(const InetAddress& localaddr) {
  int ret =
      ::bind(sockfd_, localaddr.getSockAddr(), localaddr.getSockLen());
  if (ret < 0) {
    std::cerr << "Socket::bindAddress failed: " << std::strerror(errno)
              << "\n";
    std::abort();
  }
}

void Socket::listen() {
  int ret = ::listen(sockfd_, SOMAXCONN);
  if (ret < 0) {
    std::cerr << "Socket::listen failed: " << std::strerror(errno) << "\n";
    std::abort();
  }
}

int Socket::accept(InetAddress* peeraddr) {
  sockaddr_in addr{};
  socklen_t addrlen = sizeof(addr);
  int connfd = ::accept4(sockfd_, reinterpret_cast<sockaddr*>(&addr), &addrlen,
                         SOCK_NONBLOCK | SOCK_CLOEXEC);
  if (connfd >= 0) {
    peeraddr->setSockAddr(addr);
  }
  return connfd;
}

void Socket::shutdownWrite() {
  if (::shutdown(sockfd_, SHUT_WR) < 0) {
    std::cerr << "Socket::shutdownWrite error\n";
  }
}

void Socket::setTcpNoDelay(bool on) {
  int optval = on ? 1 : 0;
  ::setsockopt(sockfd_, IPPROTO_TCP, TCP_NODELAY, &optval,
               static_cast<socklen_t>(sizeof(optval)));
}

void Socket::setReuseAddr(bool on) {
  int optval = on ? 1 : 0;
  ::setsockopt(sockfd_, SOL_SOCKET, SO_REUSEADDR, &optval,
               static_cast<socklen_t>(sizeof(optval)));
}

void Socket::setReusePort(bool on) {
  int optval = on ? 1 : 0;
  ::setsockopt(sockfd_, SOL_SOCKET, SO_REUSEPORT, &optval,
               static_cast<socklen_t>(sizeof(optval)));
}

void Socket::setKeepAlive(bool on) {
  int optval = on ? 1 : 0;
  ::setsockopt(sockfd_, SOL_SOCKET, SO_KEEPALIVE, &optval,
               static_cast<socklen_t>(sizeof(optval)));
}

int createNonblockingSocket() {
  int sockfd =
      ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_TCP);
  if (sockfd < 0) {
    std::cerr << "createNonblockingSocket failed\n";
    std::abort();
  }
  return sockfd;
}
