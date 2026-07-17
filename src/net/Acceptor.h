#pragma once

// Acceptor：监听套接字，只跑在主 EventLoop 上。
// 新连接到来时回调 NewConnectionCallback（由 TcpServer 接管并分发到 IO 线程）。
#include "Channel.h"
#include "Socket.h"
#include "noncopyable.h"

#include <functional>

class Acceptor : noncopyable {
 public:
  using NewConnectionCallback =
      std::function<void(int sockfd, const InetAddress&)>;

  Acceptor(EventLoop* loop, const InetAddress& listenAddr, bool reuseport);
  ~Acceptor();

  void setNewConnectionCallback(const NewConnectionCallback& cb) {
    newConnectionCallback_ = cb;
  }

  void listen();
  bool listening() const { return listening_; }

 private:
  // ET 模式下循环 accept 直到 EAGAIN。
  void handleRead();

  EventLoop* loop_;
  Socket acceptSocket_;
  Channel acceptChannel_;
  NewConnectionCallback newConnectionCallback_;
  bool listening_;
  int idleFd_;  // 预留 fd：fd 耗尽(EMFILE)时先腾出一个再 accept 丢掉，避免活锁
};
