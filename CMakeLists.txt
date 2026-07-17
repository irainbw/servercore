# TCP 长连接 + epoll（one loop per thread）示例工程
# 产物：app（Echo 服务）、echo_client、bench_client（压测）
cmake_minimum_required(VERSION 3.10)
project(TcpServer LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # 供 clangd / IDE 使用
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(NET_SOURCES
  src/net/Channel.cpp
  src/net/Poller.cpp
  src/net/EventLoop.cpp
  src/net/InetAddress.cpp
  src/net/Socket.cpp
  src/net/Buffer.cpp
  src/net/Acceptor.cpp
  src/net/TcpConnection.cpp
  src/net/EventLoopThread.cpp
  src/net/EventLoopThreadPool.cpp
  src/net/TcpServer.cpp
)

set(APP_SOURCES
  src/app/EchoServer.cpp
)

add_executable(app
  main.cpp
  ${NET_SOURCES}
  ${APP_SOURCES}
)

target_include_directories(app PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(app PRIVATE -Wall -Wextra -Wpedantic)

target_link_libraries(app PRIVATE pthread)

add_executable(echo_client tools/echo_client.cpp)
target_compile_options(echo_client PRIVATE -Wall -Wextra -Wpedantic)

add_executable(bench_client tools/bench_client.cpp)
target_compile_options(bench_client PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(bench_client PRIVATE pthread)
