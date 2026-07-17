#pragma once

// Socket：RAII 管理 sockfd，封装 bind/listen/accept 与常用 TCP 选项。
#include "noncopyable.h"

class InetAddress;

class Socket : noncopyable {
 public:
  explicit Socket(int sockfd) : sockfd_(sockfd) {}
  ~Socket();  // close(sockfd_)

  int fd() const { return sockfd_; }
  void bindAddress(const InetAddress& localaddr);
  void listen();
  // accept4：返回非阻塞 + CLOEXEC 的已连接 fd；失败返回 -1。
  int accept(InetAddress* peeraddr);
  void shutdownWrite();

  void setTcpNoDelay(bool on);  // 关闭 Nagle，降低延迟
  void setReuseAddr(bool on);
  void setReusePort(bool on);
  void setKeepAlive(bool on);

 private:
  const int sockfd_;
};

// 创建非阻塞 TCP socket（SOCK_NONBLOCK | SOCK_CLOEXEC）。
int createNonblockingSocket();
