#pragma once

// 网络层回调类型定义（muduo 风格）。
#include <functional>
#include <memory>

class Buffer;
class TcpConnection;

using TcpConnectionPtr = std::shared_ptr<TcpConnection>;

// 连接建立或断开时回调（通过 conn->connected() 区分 UP/DOWN）。
using ConnectionCallback = std::function<void(const TcpConnectionPtr&)>;
// TcpServer 内部移除连接用。
using CloseCallback = std::function<void(const TcpConnectionPtr&)>;
// 发送缓冲区写完时回调。
using WriteCompleteCallback = std::function<void(const TcpConnectionPtr&)>;
// 可读数据到达；业务层通常再交给编解码器做粘包拆包。
using MessageCallback = std::function<void(const TcpConnectionPtr&, Buffer*)>;
// 发送缓冲超过高水位时回调，便于反压。
using HighWaterMarkCallback =
    std::function<void(const TcpConnectionPtr&, size_t)>;
