// 简单功能验证客户端：连上后连续发两包（粘包场景），校验 echo。
// 用法: ./echo_client [message] [port]
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static bool sendAll(int fd, const void* data, size_t len) {
  const char* p = static_cast<const char*>(data);
  size_t left = len;
  while (left > 0) {
    ssize_t n = ::send(fd, p, left, 0);
    if (n <= 0) {
      return false;
    }
    p += n;
    left -= static_cast<size_t>(n);
  }
  return true;
}

static bool recvAll(int fd, void* data, size_t len) {
  char* p = static_cast<char*>(data);
  size_t left = len;
  while (left > 0) {
    ssize_t n = ::recv(fd, p, left, 0);
    if (n <= 0) {
      return false;
    }
    p += n;
    left -= static_cast<size_t>(n);
  }
  return true;
}

int main(int argc, char* argv[]) {
  const char* host = "127.0.0.1";
  uint16_t port = 8080;
  std::string message = "hello-epoll";
  if (argc > 1) {
    message = argv[1];
  }
  if (argc > 2) {
    port = static_cast<uint16_t>(std::atoi(argv[2]));
  }

  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    perror("socket");
    return 1;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  ::inet_pton(AF_INET, host, &addr.sin_addr);

  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    perror("connect");
    return 1;
  }

  // sticky packet test: send two messages back-to-back
  std::vector<std::string> msgs = {message, message + "-2"};
  for (const auto& msg : msgs) {
    int32_t be32 = htonl(static_cast<uint32_t>(msg.size()));
    if (!sendAll(fd, &be32, sizeof(be32)) ||
        !sendAll(fd, msg.data(), msg.size())) {
      std::cerr << "send failed\n";
      return 1;
    }
  }

  for (const auto& expected : msgs) {
    int32_t be32 = 0;
    if (!recvAll(fd, &be32, sizeof(be32))) {
      std::cerr << "recv header failed\n";
      return 1;
    }
    int32_t len = ntohl(static_cast<uint32_t>(be32));
    std::string body(static_cast<size_t>(len), '\0');
    if (!recvAll(fd, body.data(), static_cast<size_t>(len))) {
      std::cerr << "recv body failed\n";
      return 1;
    }
    std::cout << "echo: " << body << "\n";
    if (body != expected) {
      std::cerr << "mismatch, expected: " << expected << "\n";
      return 1;
    }
  }

  std::cout << "OK\n";
  ::close(fd);
  return 0;
}
