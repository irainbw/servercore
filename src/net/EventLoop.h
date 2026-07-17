#pragma once

// EventLoop：one loop per thread 的核心。
// 每个线程最多一个 EventLoop；只允许本线程调用 loop()/updateChannel。
// 跨线程任务通过 eventfd 唤醒 + pendingFunctors_ 队列投递。
#include "noncopyable.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class Channel;
class Poller;

class EventLoop : noncopyable {
 public:
  using Functor = std::function<void()>;

  EventLoop();
  ~EventLoop();

  // 进入事件循环：epoll_wait -> 分发 Channel -> 执行挂起任务。
  void loop();
  void quit();

  // 若已在 loop 线程则立即执行，否则排队到 loop 线程。
  void runInLoop(Functor cb);
  // 总是入队，必要时 wakeup。
  void queueInLoop(Functor cb);

  void wakeup();
  void updateChannel(Channel* channel);
  void removeChannel(Channel* channel);
  bool hasChannel(Channel* channel);

  bool isInLoopThread() const {
    return threadId_ == std::this_thread::get_id();
  }
  void assertInLoopThread() {
    if (!isInLoopThread()) {
      abortNotInLoopThread();
    }
  }

  static EventLoop* getEventLoopOfCurrentThread();

 private:
  void abortNotInLoopThread();
  void handleRead();  // 读空 wakeupFd_，清除可读状态
  void doPendingFunctors();

  using ChannelList = std::vector<Channel*>;

  std::atomic<bool> looping_;
  std::atomic<bool> quit_;
  std::atomic<bool> callingPendingFunctors_;
  const std::thread::id threadId_;

  std::unique_ptr<Poller> poller_;
  int wakeupFd_;  // eventfd，用于跨线程唤醒 epoll_wait
  std::unique_ptr<Channel> wakeupChannel_;

  ChannelList activeChannels_;

  std::mutex mutex_;
  std::vector<Functor> pendingFunctors_;  // 受 mutex_ 保护
};
