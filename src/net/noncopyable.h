#pragma once

// 禁止拷贝基类：网络对象（EventLoop/Connection 等）不可复制，避免重复关闭 fd。
class noncopyable {
 public:
  noncopyable(const noncopyable&) = delete;
  noncopyable& operator=(const noncopyable&) = delete;

 protected:
  noncopyable() = default;
  ~noncopyable() = default;
};
