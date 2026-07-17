#pragma once

// EventLoopThread：在新线程中创建并运行一个 EventLoop。
#include "noncopyable.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class EventLoop;

class EventLoopThread : noncopyable {
 public:
  using ThreadInitCallback = std::function<void(EventLoop*)>;

  explicit EventLoopThread(const ThreadInitCallback& cb = ThreadInitCallback(),
                           const std::string& name = std::string());
  ~EventLoopThread();

  // 启动线程并阻塞等到 EventLoop 构造完成，返回其指针（仅在该线程有效）。
  EventLoop* startLoop();

 private:
  void threadFunc();

  EventLoop* loop_;
  bool exiting_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable cond_;
  ThreadInitCallback callback_;
};
