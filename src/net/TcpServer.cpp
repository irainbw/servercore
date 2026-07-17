#include "TcpServer.h"

#include "Acceptor.h"
#include "EventLoop.h"
#include "EventLoopThreadPool.h"
#include "Socket.h"
#include "TcpConnection.h"

#include <sys/socket.h>

#include <cassert>
#include <cstdio>
#include <iostream>

namespace {
InetAddress getLocalAddr(int sockfd) {
  sockaddr_in localaddr{};
  socklen_t addrlen = sizeof(localaddr);
  if (::getsockname(sockfd, reinterpret_cast<sockaddr*>(&localaddr),
                    &addrlen) < 0) {
    std::cerr << "getLocalAddr failed\n";
  }
  return InetAddress(localaddr);
}
}  // namespace

TcpServer::TcpServer(EventLoop* loop, const InetAddress& listenAddr,
                     const std::string& nameArg, Option option)
    : loop_(loop),
      ipPort_(listenAddr.toIpPort()),
      name_(nameArg),
      acceptor_(std::make_unique<Acceptor>(
          loop, listenAddr, option == kReusePort)),
      threadPool_(std::make_shared<EventLoopThreadPool>(loop, name_)),
      connectionCallback_([](const TcpConnectionPtr& conn) {
        std::cout << conn->peerAddress().toIpPort()
                  << (conn->connected() ? " connected\n" : " disconnected\n");
      }),
      messageCallback_([](const TcpConnectionPtr&, Buffer* buf) {
        buf->retrieveAll();
      }),
      started_(false),
      nextConnId_(1) {
  acceptor_->setNewConnectionCallback(
      [this](int sockfd, const InetAddress& peerAddr) {
        newConnection(sockfd, peerAddr);
      });
}

TcpServer::~TcpServer() {
  loop_->assertInLoopThread();
  for (auto& item : connections_) {
    TcpConnectionPtr conn(item.second);
    item.second.reset();
    conn->getLoop()->runInLoop([conn] { conn->connectDestroyed(); });
  }
}

void TcpServer::setThreadNum(int numThreads) {
  assert(numThreads >= 0);
  threadPool_->setThreadNum(numThreads);
}

void TcpServer::start() {
  if (!started_.exchange(true)) {
    threadPool_->start(threadInitCallback_);
    assert(!acceptor_->listening());
    loop_->runInLoop([this] { acceptor_->listen(); });
  }
}

void TcpServer::newConnection(int sockfd, const InetAddress& peerAddr) {
  loop_->assertInLoopThread();
  EventLoop* ioLoop = threadPool_->getNextLoop();
  char buf[64];
  snprintf(buf, sizeof(buf), "-%s#%d", ipPort_.c_str(), nextConnId_);
  ++nextConnId_;
  std::string connName = name_ + buf;

  InetAddress localAddr(getLocalAddr(sockfd));
  TcpConnectionPtr conn(
      std::make_shared<TcpConnection>(ioLoop, connName, sockfd, localAddr,
                                      peerAddr));
  connections_[connName] = conn;
  conn->setConnectionCallback(connectionCallback_);
  conn->setMessageCallback(messageCallback_);
  conn->setWriteCompleteCallback(writeCompleteCallback_);
  conn->setCloseCallback(
      [this](const TcpConnectionPtr& c) { removeConnection(c); });
  ioLoop->runInLoop([conn] { conn->connectEstablished(); });
}

void TcpServer::removeConnection(const TcpConnectionPtr& conn) {
  loop_->runInLoop([this, conn] { removeConnectionInLoop(conn); });
}

void TcpServer::removeConnectionInLoop(const TcpConnectionPtr& conn) {
  loop_->assertInLoopThread();
  size_t n = connections_.erase(conn->name());
  (void)n;
  assert(n == 1);
  EventLoop* ioLoop = conn->getLoop();
  ioLoop->queueInLoop([conn] { conn->connectDestroyed(); });
}
