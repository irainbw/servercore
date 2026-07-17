#include "TcpConnection.h"

#include "Channel.h"
#include "EventLoop.h"
#include "Socket.h"

#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cerrno>
#include <cstring>
#include <iostream>

TcpConnection::TcpConnection(EventLoop* loop, const std::string& nameArg,
                             int sockfd, const InetAddress& localAddr,
                             const InetAddress& peerAddr)
    : loop_(loop),
      name_(nameArg),
      state_(kConnecting),
      socket_(std::make_unique<Socket>(sockfd)),
      channel_(std::make_unique<Channel>(loop, sockfd)),
      localAddr_(localAddr),
      peerAddr_(peerAddr),
      highWaterMark_(64 * 1024 * 1024) {
  channel_->setReadCallback([this] { handleRead(); });
  channel_->setWriteCallback([this] { handleWrite(); });
  channel_->setCloseCallback([this] { handleClose(); });
  channel_->setErrorCallback([this] { handleError(); });
  socket_->setKeepAlive(true);
  socket_->setTcpNoDelay(true);
}

TcpConnection::~TcpConnection() {
  assert(state_ == kDisconnected);
}

void TcpConnection::send(const std::string& message) {
  send(message.data(), message.size());
}

void TcpConnection::send(const void* data, size_t len) {
  if (state_ == kConnected) {
    if (loop_->isInLoopThread()) {
      sendInLoop(data, len);
    } else {
      std::string message(static_cast<const char*>(data), len);
      loop_->runInLoop([self = shared_from_this(), msg = std::move(message)] {
        self->sendInLoop(msg.data(), msg.size());
      });
    }
  }
}

void TcpConnection::send(Buffer* buf) {
  if (state_ == kConnected) {
    if (loop_->isInLoopThread()) {
      sendInLoop(buf->peek(), buf->readableBytes());
      buf->retrieveAll();
    } else {
      std::string message = buf->retrieveAllAsString();
      loop_->runInLoop([self = shared_from_this(), msg = std::move(message)] {
        self->sendInLoop(msg.data(), msg.size());
      });
    }
  }
}

void TcpConnection::sendInLoop(const void* data, size_t len) {
  loop_->assertInLoopThread();
  ssize_t nwrote = 0;
  size_t remaining = len;
  bool faultError = false;

  if (state_ == kDisconnected) {
    std::cerr << "disconnected, give up writing\n";
    return;
  }

  // If no data queued in output buffer, try writing directly.
  if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0) {
    nwrote = ::write(channel_->fd(), data, len);
    if (nwrote >= 0) {
      remaining = len - static_cast<size_t>(nwrote);
      if (remaining == 0 && writeCompleteCallback_) {
        loop_->queueInLoop(
            [cb = writeCompleteCallback_, self = shared_from_this()] {
              cb(self);
            });
      }
    } else {
      nwrote = 0;
      if (errno != EWOULDBLOCK) {
        if (errno == EPIPE || errno == ECONNRESET) {
          faultError = true;
        }
      }
    }
  }

  if (!faultError && remaining > 0) {
    size_t oldLen = outputBuffer_.readableBytes();
    if (oldLen + remaining >= highWaterMark_ && oldLen < highWaterMark_ &&
        highWaterMarkCallback_) {
      loop_->queueInLoop([cb = highWaterMarkCallback_,
                          self = shared_from_this(),
                          mark = oldLen + remaining] { cb(self, mark); });
    }
    outputBuffer_.append(static_cast<const char*>(data) + nwrote, remaining);
    if (!channel_->isWriting()) {
      channel_->enableWriting();
    }
  }
}

void TcpConnection::shutdown() {
  if (state_ == kConnected) {
    setState(kDisconnecting);
    loop_->runInLoop([self = shared_from_this()] { self->shutdownInLoop(); });
  }
}

void TcpConnection::shutdownInLoop() {
  loop_->assertInLoopThread();
  if (!channel_->isWriting()) {
    socket_->shutdownWrite();
  }
}

void TcpConnection::forceClose() {
  if (state_ == kConnected || state_ == kDisconnecting) {
    setState(kDisconnecting);
    loop_->queueInLoop(
        [self = shared_from_this()] { self->forceCloseInLoop(); });
  }
}

void TcpConnection::forceCloseInLoop() {
  loop_->assertInLoopThread();
  if (state_ == kConnected || state_ == kDisconnecting) {
    handleClose();
  }
}

void TcpConnection::connectEstablished() {
  loop_->assertInLoopThread();
  assert(state_ == kConnecting);
  setState(kConnected);
  channel_->enableReading();
  connectionCallback_(shared_from_this());
}

void TcpConnection::connectDestroyed() {
  loop_->assertInLoopThread();
  if (state_ == kConnected) {
    setState(kDisconnected);
    channel_->disableAll();
    connectionCallback_(shared_from_this());
  }
  channel_->remove();
}

void TcpConnection::handleRead() {
  loop_->assertInLoopThread();
  int savedErrno = 0;
  // ET: read until EAGAIN
  while (true) {
    ssize_t n = inputBuffer_.readFd(channel_->fd(), &savedErrno);
    if (n > 0) {
      if (messageCallback_) {
        messageCallback_(shared_from_this(), &inputBuffer_);
      }
      // continue reading in ET mode
    } else if (n == 0) {
      handleClose();
      break;
    } else {
      if (savedErrno == EAGAIN || savedErrno == EWOULDBLOCK) {
        break;
      }
      handleError();
      break;
    }
  }
}

void TcpConnection::handleWrite() {
  loop_->assertInLoopThread();
  if (channel_->isWriting()) {
    // ET: write until EAGAIN or buffer empty
    while (outputBuffer_.readableBytes() > 0) {
      ssize_t n =
          ::write(channel_->fd(), outputBuffer_.peek(), outputBuffer_.readableBytes());
      if (n > 0) {
        outputBuffer_.retrieve(static_cast<size_t>(n));
        if (outputBuffer_.readableBytes() == 0) {
          channel_->disableWriting();
          if (writeCompleteCallback_) {
            loop_->queueInLoop(
                [cb = writeCompleteCallback_, self = shared_from_this()] {
                  cb(self);
                });
          }
          if (state_ == kDisconnecting) {
            shutdownInLoop();
          }
          break;
        }
      } else {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          break;
        }
        std::cerr << "TcpConnection::handleWrite error\n";
        break;
      }
    }
  }
}

void TcpConnection::handleClose() {
  loop_->assertInLoopThread();
  assert(state_ == kConnected || state_ == kDisconnecting);
  setState(kDisconnected);
  channel_->disableAll();
  TcpConnectionPtr guardThis(shared_from_this());
  connectionCallback_(guardThis);
  closeCallback_(guardThis);
}

void TcpConnection::handleError() {
  int err = 0;
  socklen_t errlen = sizeof(err);
  if (::getsockopt(channel_->fd(), SOL_SOCKET, SO_ERROR, &err, &errlen) < 0) {
    err = errno;
  }
  std::cerr << "TcpConnection::handleError [" << name_
            << "] - SO_ERROR = " << err << " " << std::strerror(err) << "\n";
}
