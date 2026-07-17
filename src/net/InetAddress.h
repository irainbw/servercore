#pragma once

// InetAddress：IPv4 地址封装（sockaddr_in）。
#include "noncopyable.h"

#include <netinet/in.h>

#include <cstdint>
#include <string>

class InetAddress {
 public:
  // port：主机字节序；loopbackOnly=true 时绑定 127.0.0.1。
  explicit InetAddress(uint16_t port = 0, bool loopbackOnly = false);
  InetAddress(const std::string& ip, uint16_t port);
  explicit InetAddress(const sockaddr_in& addr) : addr_(addr) {}

  std::string toIp() const;
  std::string toIpPort() const;
  uint16_t port() const;

  const sockaddr* getSockAddr() const {
    return reinterpret_cast<const sockaddr*>(&addr_);
  }
  void setSockAddr(const sockaddr_in& addr) { addr_ = addr; }
  socklen_t getSockLen() const { return sizeof(addr_); }

 private:
  sockaddr_in addr_{};
};
