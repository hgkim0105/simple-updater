#pragma once

#include <chrono>
#include <cstdint>
#include <csignal>
#include <cstdlib>
#include <sstream>
#include <string>
#include <thread>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <filesystem>

namespace testutil {

inline int pick_port() {
#ifndef _WIN32
  int s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) return 18080;
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(s);
    return 18080;
  }
  socklen_t len = sizeof(addr);
  ::getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len);
  int port = ntohs(addr.sin_port);
  ::close(s);
  return port;
#else
  return 18080;
#endif
}

struct HttpServer {
  std::filesystem::path root;
  int port = 0;
  int pid = -1;

  explicit HttpServer(std::filesystem::path dir) : root(std::move(dir)) {
    port = pick_port();
#ifndef _WIN32
    pid = ::fork();
    if (pid == 0) {
      std::string p = std::to_string(port);
      ::execlp("python3", "python3", "-u", "-m", "http.server", p.c_str(), "--bind", "127.0.0.1",
               "--directory", root.c_str(), static_cast<char*>(nullptr));
      ::_exit(127);
    }
    for (int i = 0; i < 40; ++i) {
      int c = ::socket(AF_INET, SOCK_STREAM, 0);
      if (c >= 0) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(static_cast<uint16_t>(port));
        int ok = ::connect(c, reinterpret_cast<sockaddr*>(&a), sizeof(a));
        ::close(c);
        if (ok == 0) break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
#endif
  }

  std::string origin() const { return "http://127.0.0.1:" + std::to_string(port); }

  ~HttpServer() {
#ifndef _WIN32
    if (pid > 0) {
      ::kill(pid, SIGTERM);
    }
#endif
  }
};

}  // namespace testutil
