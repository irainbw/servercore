// Echo 服务器入口。
// 架构：主 EventLoop accept + N 个 IO 线程（epoll ET）处理长连接；
// 协议：4 字节大端长度前缀 + payload（见 LengthHeaderCodec）。
#include "app/EchoServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>

namespace {

void printUsage(const char* prog) {
  std::cerr << "Usage: " << prog << " [--port PORT] [--threads N]\n"
            << "  --port     listen port (default 8080)\n"
            << "  --threads  IO thread count (default hardware_concurrency)\n";
}

}  // namespace

int main(int argc, char** argv) {
  uint16_t port = 8080;
  int numThreads = static_cast<int>(std::thread::hardware_concurrency());
  if (numThreads <= 0) {
    numThreads = 4;
  }

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      port = static_cast<uint16_t>(std::atoi(argv[++i]));
    } else if (std::strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
      numThreads = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--help") == 0 ||
               std::strcmp(argv[i], "-h") == 0) {
      printUsage(argv[0]);
      return 0;
    } else {
      printUsage(argv[0]);
      return 1;
    }
  }

  if (numThreads < 0) {
    std::cerr << "threads must be >= 0\n";
    return 1;
  }

  std::cout << "EchoServer starting on port " << port << " with " << numThreads
            << " IO threads\n";

  EventLoop loop;                      // 主 Reactor
  InetAddress listenAddr(port);
  EchoServer server(&loop, listenAddr, numThreads);
  server.start();
  loop.loop();  // 阻塞直到进程退出
  return 0;
}
