#include "EchoServer.h"

#include <iostream>

EchoServer::EchoServer(EventLoop* loop, const InetAddress& listenAddr,
                       int numThreads)
    : server_(loop, listenAddr, "EchoServer"),
      codec_([this](const TcpConnectionPtr& conn, const std::string& msg) {
        onStringMessage(conn, msg);
      }) {
  server_.setConnectionCallback(
      [this](const TcpConnectionPtr& conn) { onConnection(conn); });
  // 原始字节流先交给 codec 拆包，再进入业务 onStringMessage。
  server_.setMessageCallback(
      [this](const TcpConnectionPtr& conn, Buffer* buf) {
        codec_.onMessage(conn, buf);
      });
  server_.setThreadNum(numThreads);
}

void EchoServer::start() { server_.start(); }

void EchoServer::onConnection(const TcpConnectionPtr& conn) {
  std::cout << "EchoServer - " << conn->peerAddress().toIpPort() << " -> "
            << conn->localAddress().toIpPort() << " is "
            << (conn->connected() ? "UP" : "DOWN") << std::endl;
}

void EchoServer::onStringMessage(const TcpConnectionPtr& conn,
                                 const std::string& message) {
  codec_.send(conn, message);  // 原样 echo
}
