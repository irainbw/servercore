#pragma once

// Poller：对 Linux epoll 的薄封装（边沿触发 ET），供 EventLoop 使用。
#include "noncopyable.h"

#include <map>
#include <vector>

struct epoll_event;

class Channel;
class EventLoop;

class Poller : noncopyable {
 public:
  using ChannelList = std::vector<Channel*>;

  explicit Poller(EventLoop* loop);
  ~Poller();

  // 阻塞等待就绪事件，结果写入 activeChannels。
  void poll(int timeoutMs, ChannelList* activeChannels);
  void updateChannel(Channel* channel);
  void removeChannel(Channel* channel);
  bool hasChannel(Channel* channel) const;

 private:
  static const int kInitEventListSize = 16;

  void fillActiveChannels(int numEvents, ChannelList* activeChannels) const;
  void update(int operation, Channel* channel);

  using ChannelMap = std::map<int, Channel*>;

  EventLoop* ownerLoop_;
  int epollfd_;
  std::vector<epoll_event> events_;  // epoll_wait 输出缓冲，可动态扩容
  ChannelMap channels_;              // fd -> Channel*
};
