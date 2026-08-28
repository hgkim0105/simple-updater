#pragma once

#include <optional>
#include <string>
#include <utility>

namespace updater {

template <typename T>
struct Result {
  std::optional<T> value;
  std::string error;

  bool ok() const { return value.has_value(); }
  explicit operator bool() const { return ok(); }

  T& operator*() { return *value; }
  const T& operator*() const { return *value; }
  T* operator->() { return &*value; }
  const T* operator->() const { return &*value; }

  static Result Ok(T v) { return Result{std::move(v), {}}; }
  static Result Err(std::string e) { return Result{std::nullopt, std::move(e)}; }
};

struct Status {
  std::string error;

  bool ok() const { return error.empty(); }
  explicit operator bool() const { return ok(); }

  static Status Ok() { return Status{}; }
  static Status Err(std::string e) { return Status{std::move(e)}; }
};

}  // namespace updater
