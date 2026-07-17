// 并发压测客户端：保持 N 条长连接，统计 QPS / P50 / P99。
// 用法: ./bench_client --port 8080 --connections 1000 --duration 10 --size 64
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

namespace {

bool sendAll(int fd, const void* data, size_t len) {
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

bool recvAll(int fd, void* data, size_t len) {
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

int connectOne(const char* host, uint16_t port) {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return -1;
  }
  int one = 1;
  ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (::inet_pton(AF_INET, host, &addr.sin_addr) <= 0) {
    ::close(fd);
    return -1;
  }
  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

void printUsage(const char* prog) {
  std::cerr
      << "Usage: " << prog << " [options]\n"
      << "  --host HOST           default 127.0.0.1\n"
      << "  --port PORT           default 8080\n"
      << "  --connections N       long-lived connections (default 100)\n"
      << "  --duration SECONDS    benchmark duration (default 10)\n"
      << "  --size BYTES          payload size (default 64)\n"
      << "  --threads N           client worker threads (default min(connections, hw))\n"
      << "  --warmup SECONDS      warmup before sampling (default 1)\n";
}

double percentile(std::vector<double>& sorted, double p) {
  if (sorted.empty()) {
    return 0.0;
  }
  const double idx = (p / 100.0) * (sorted.size() - 1);
  const size_t lo = static_cast<size_t>(idx);
  const size_t hi = std::min(lo + 1, sorted.size() - 1);
  const double frac = idx - static_cast<double>(lo);
  return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

}  // namespace

int main(int argc, char* argv[]) {
  const char* host = "127.0.0.1";
  uint16_t port = 8080;
  int connections = 100;
  int durationSec = 10;
  int payloadSize = 64;
  int threads = 0;
  int warmupSec = 1;

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
      host = argv[++i];
    } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      port = static_cast<uint16_t>(std::atoi(argv[++i]));
    } else if (std::strcmp(argv[i], "--connections") == 0 && i + 1 < argc) {
      connections = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
      durationSec = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
      payloadSize = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
      threads = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--warmup") == 0 && i + 1 < argc) {
      warmupSec = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--help") == 0 ||
               std::strcmp(argv[i], "-h") == 0) {
      printUsage(argv[0]);
      return 0;
    } else {
      printUsage(argv[0]);
      return 1;
    }
  }

  if (connections <= 0 || durationSec <= 0 || payloadSize <= 0) {
    std::cerr << "connections/duration/size must be > 0\n";
    return 1;
  }
  if (payloadSize > 64 * 1024) {
    std::cerr << "size must be <= 65536 (server max)\n";
    return 1;
  }
  if (threads <= 0) {
    const int hw = static_cast<int>(std::thread::hardware_concurrency());
    threads = std::min(connections, hw > 0 ? hw : 4);
  }

  std::string payload(static_cast<size_t>(payloadSize), 'x');
  const int32_t beLen = htonl(static_cast<uint32_t>(payloadSize));

  std::cout << "Connecting " << connections << " clients to " << host << ":"
            << port << " ...\n";

  std::vector<int> fds;
  fds.reserve(static_cast<size_t>(connections));
  for (int i = 0; i < connections; ++i) {
    int fd = connectOne(host, port);
    if (fd < 0) {
      std::cerr << "connect failed at #" << i << ": " << std::strerror(errno)
                << "\n";
      break;
    }
    fds.push_back(fd);
  }
  if (fds.empty()) {
    std::cerr << "no connections established\n";
    return 1;
  }
  std::cout << "Established " << fds.size() << " connections, "
            << threads << " worker threads\n"
            << "warmup " << warmupSec << "s, duration " << durationSec
            << "s, payload " << payloadSize << " bytes\n";

  std::atomic<bool> sampling{false};
  std::atomic<bool> stop{false};
  std::atomic<uint64_t> okCount{0};
  std::atomic<uint64_t> errCount{0};

  std::mutex latMutex;
  std::vector<double> latenciesMs;
  latenciesMs.reserve(1 << 20);

  auto worker = [&](size_t begin, size_t end) {
    std::vector<double> localLat;
    localLat.reserve(1 << 16);
    uint64_t localOk = 0;
    uint64_t localErr = 0;

    while (!stop.load(std::memory_order_relaxed)) {
      for (size_t i = begin; i < end && !stop.load(std::memory_order_relaxed);
           ++i) {
        const int fd = fds[i];
        const auto t0 = std::chrono::steady_clock::now();
        if (!sendAll(fd, &beLen, sizeof(beLen)) ||
            !sendAll(fd, payload.data(), payload.size())) {
          ++localErr;
          continue;
        }

        int32_t hdr = 0;
        if (!recvAll(fd, &hdr, sizeof(hdr))) {
          ++localErr;
          continue;
        }
        const int32_t len = ntohl(static_cast<uint32_t>(hdr));
        if (len != payloadSize) {
          ++localErr;
          continue;
        }
        std::string body(static_cast<size_t>(len), '\0');
        if (!recvAll(fd, body.data(), body.size())) {
          ++localErr;
          continue;
        }
        const auto t1 = std::chrono::steady_clock::now();
        if (sampling.load(std::memory_order_relaxed)) {
          const double ms =
              std::chrono::duration<double, std::milli>(t1 - t0).count();
          localLat.push_back(ms);
          ++localOk;
        }
      }
    }

    okCount.fetch_add(localOk, std::memory_order_relaxed);
    errCount.fetch_add(localErr, std::memory_order_relaxed);
    if (!localLat.empty()) {
      std::lock_guard<std::mutex> lock(latMutex);
      latenciesMs.insert(latenciesMs.end(), localLat.begin(), localLat.end());
    }
  };

  std::vector<std::thread> workers;
  const size_t n = fds.size();
  const size_t per = (n + static_cast<size_t>(threads) - 1) /
                     static_cast<size_t>(threads);
  for (int t = 0; t < threads; ++t) {
    const size_t begin = static_cast<size_t>(t) * per;
    if (begin >= n) {
      break;
    }
    const size_t end = std::min(begin + per, n);
    workers.emplace_back(worker, begin, end);
  }

  if (warmupSec > 0) {
    std::this_thread::sleep_for(std::chrono::seconds(warmupSec));
  }
  sampling.store(true, std::memory_order_relaxed);
  const auto benchStart = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(std::chrono::seconds(durationSec));
  sampling.store(false, std::memory_order_relaxed);
  const auto benchEnd = std::chrono::steady_clock::now();
  stop.store(true, std::memory_order_relaxed);

  for (auto& th : workers) {
    th.join();
  }

  const double elapsed =
      std::chrono::duration<double>(benchEnd - benchStart).count();
  const uint64_t ok = okCount.load();
  const uint64_t err = errCount.load();
  const double qps = elapsed > 0.0 ? static_cast<double>(ok) / elapsed : 0.0;

  std::sort(latenciesMs.begin(), latenciesMs.end());
  const double p50 = percentile(latenciesMs, 50.0);
  const double p90 = percentile(latenciesMs, 90.0);
  const double p99 = percentile(latenciesMs, 99.0);
  const double avg =
      latenciesMs.empty()
          ? 0.0
          : std::accumulate(latenciesMs.begin(), latenciesMs.end(), 0.0) /
                static_cast<double>(latenciesMs.size());

  std::cout << "\n========== bench result ==========\n"
            << "connections : " << fds.size() << "\n"
            << "duration    : " << elapsed << " s\n"
            << "ok          : " << ok << "\n"
            << "errors      : " << err << "\n"
            << "QPS         : " << static_cast<uint64_t>(qps) << "\n"
            << "latency avg : " << avg << " ms\n"
            << "latency p50 : " << p50 << " ms\n"
            << "latency p90 : " << p90 << " ms\n"
            << "latency p99 : " << p99 << " ms\n"
            << "==================================\n";

  for (int fd : fds) {
    ::close(fd);
  }
  return err > 0 && ok == 0 ? 1 : 0;
}
