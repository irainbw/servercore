#pragma once

// TcpConnection：一条已建立 TCP 连接的封装（生命周期由 shared_ptr 管理）。
// 读/写/关闭回调都在所属 EventLoop 线程执行；跨线程 send 会 queueInLoop。
#include "Buffer.h"
#include "Callbacks.h"
#include "InetAddress.h"
#include "noncopyable.h"

#include <atomic>
#include <memory>
#include <string>

class Channel;
class EventLoop;
class Socket;

class TcpConnection : noncopyable,
                      public std::enable_shared_from_this<TcpConnection> {
 public:
  TcpConnection(EventLoop* loop, const std::string& name, int sockfd,
                const InetAddress& localAddr, const InetAddress& peerAddr);
  ~TcpConnection();

  EventLoop* getLoop() const { return loop_; }
  const std::string& name() const { return name_; }
  const InetAddress& localAddress() const { return localAddr_; }
  const InetAddress& peerAddress() const { return peerAddr_; }
  bool connected() const { return state_ == kConnected; }

  void send(const void* data, size_t len);
  void send(const std::string& message);
  void send(Buffer* buf);
  void shutdown();   // 半关闭写端（优雅）
  void forceClose(); // 强制关闭

  void setConnectionCallback(const ConnectionCallback& cb) {
    connectionCallback_ = cb;
  }
  void setMessageCallback(const MessageCallback& cb) { messageCallback_ = cb; }
  void setWriteCompleteCallback(const WriteCompleteCallback& cb) {
    writeCompleteCallback_ = cb;
  }
  void setHighWaterMarkCallback(const HighWaterMarkCallback& cb,
                                size_t highWaterMark) {
    highWaterMarkCallback_ = cb;
    highWaterMark_ = highWaterMark;
  }
  void setCloseCallback(const CloseCallback& cb) { closeCallback_ = cb; }

  // 由 TcpServer 在 IO 线程调用：注册读事件并通知业务「连接建立」。
  void connectEstablished();
  // 从 Poller 移除 Channel，并在仍为 Connected 时通知业务「连接销毁」。
  void connectDestroyed();

 private:
  enum StateE { kDisconnected, kConnecting, kConnected, kDisconnecting };

  void setState(StateE s) { state_ = s; }
  void handleRead();
  void handleWrite();
  void handleClose();
  void handleError();
  void sendInLoop(const void* data, size_t len);
  void shutdownInLoop();
  void forceCloseInLoop();

  EventLoop* loop_;
  const std::string name_;
  std::atomic<StateE> state_;
  std::unique_ptr<Socket> socket_;
  std::unique_ptr<Channel> channel_;
  const InetAddress localAddr_;
  const InetAddress peerAddr_;

  ConnectionCallback connectionCallback_;
  MessageCallback messageCallback_;
  WriteCompleteCallback writeCompleteCallback_;
  HighWaterMarkCallback highWaterMarkCallback_;
  CloseCallback closeCallback_;
  size_t highWaterMark_;

  Buffer inputBuffer_;   // 内核 -> 用户
  Buffer outputBuffer_;  // 用户 -> 内核（写不全时暂存）
};
