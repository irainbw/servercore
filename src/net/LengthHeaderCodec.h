#pragma once

// LengthHeaderCodec：应用层粘包/半包处理。
// 报文格式：| 4 字节大端长度 N | N 字节 payload |，单包上限 64KB。
#include "Buffer.h"
#include "Callbacks.h"
#include "TcpConnection.h"

#include <arpa/inet.h>

#include <functional>
#include <string>

class LengthHeaderCodec {
 public:
  using StringMessageCallback =
      std::function<void(const TcpConnectionPtr&, const std::string&)>;

  explicit LengthHeaderCodec(const StringMessageCallback& cb)
      : messageCallback_(cb) {}

  // 从 Buffer 中尽量拆出完整消息；数据不足则等待下次可读。
  void onMessage(const TcpConnectionPtr& conn, Buffer* buf) {
    while (buf->readableBytes() >= kHeaderLen) {
      int32_t be32 = buf->peekInt32();
      const int32_t len = ntohl(static_cast<uint32_t>(be32));
      if (len > kMaxMessageLen || len < 0) {
        conn->shutdown();  // 非法长度，断开连接
        break;
      }
      if (buf->readableBytes() < static_cast<size_t>(kHeaderLen + len)) {
        break;  // 半包，等后续数据
      }
      buf->retrieve(kHeaderLen);
      std::string message = buf->retrieveAsString(static_cast<size_t>(len));
      messageCallback_(conn, message);
    }
  }

  // 编码并发送：先 append body，再 prepend 长度头。
  void send(const TcpConnectionPtr& conn, const std::string& message) {
    Buffer buf;
    buf.append(message.data(), message.size());
    int32_t len = static_cast<int32_t>(message.size());
    int32_t be32 = htonl(static_cast<uint32_t>(len));
    buf.prepend(&be32, sizeof(be32));
    conn->send(&buf);
  }

  static const int kHeaderLen = sizeof(int32_t);
  static const int kMaxMessageLen = 64 * 1024;

 private:
  StringMessageCallback messageCallback_;
};
