#include "path_safety.hpp"

#include <cctype>

namespace updater {
namespace {

bool is_windows_drive_prefix(std::string_view s) {
  return s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':';
}

}  // namespace

Result<std::string> normalize_rel_path(std::string_view raw) {
  if (raw.empty()) {
    return Result<std::string>::Err("path is empty");
  }
  if (raw.find('\0') != std::string_view::npos) {
    return Result<std::string>::Err("path contains NUL");
  }
  if (raw.find('\\') != std::string_view::npos) {
    return Result<std::string>::Err("path contains backslash");
  }
  if (raw.front() == '/') {
    return Result<std::string>::Err("path is absolute");
  }
  if (is_windows_drive_prefix(raw)) {
    return Result<std::string>::Err("path has a drive prefix");
  }
  if (raw.find("//") != std::string_view::npos) {
    return Result<std::string>::Err("path has empty component");
  }

  std::string out;
  out.reserve(raw.size());
  std::size_t i = 0;
  while (i < raw.size()) {
    auto slash = raw.find('/', i);
    auto part = raw.substr(i, slash == std::string_view::npos ? raw.size() - i : slash - i);
    if (part.empty()) {
      return Result<std::string>::Err("path has empty component");
    }
    if (part == "." || part == "..") {
      return Result<std::string>::Err("path contains '.' or '..'");
    }
    if (!out.empty()) {
      out.push_back('/');
    }
    out.append(part);
    if (slash == std::string_view::npos) {
      break;
    }
    i = slash + 1;
    if (i == raw.size()) {
      return Result<std::string>::Err("path has a trailing slash");
    }
  }
  return Result<std::string>::Ok(std::move(out));
}

bool is_safe_rel_path(std::string_view raw) { return normalize_rel_path(raw).ok(); }

}  // namespace updater
