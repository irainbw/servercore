#pragma once

// EchoServer：演示业务 —— 收到完整长度前缀消息后原样回写。
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/LengthHeaderCodec.h"
#include "net/TcpServer.h"

#include <string>

class EchoServer {
 public:
  EchoServer(EventLoop* loop, const InetAddress& listenAddr, int numThreads);

  void start();

 private:
  void onConnection(const TcpConnectionPtr& conn);
  void onStringMessage(const TcpConnectionPtr& conn, const std::string& message);

  TcpServer server_;
  LengthHeaderCodec codec_;
};
