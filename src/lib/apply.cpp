#include "apply.hpp"

#include <fstream>

#include "hdiff.hpp"
#include "path_safety.hpp"

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace updater {
namespace {

struct JournalStep {
  std::string path;
  bool created = false;
  bool had_backup = false;
};

struct ExclusiveLock {
#ifdef _WIN32
  void* handle = nullptr;
#else
  int fd = -1;
#endif

  ExclusiveLock() = default;
  ExclusiveLock(const ExclusiveLock&) = delete;
  ExclusiveLock& operator=(const ExclusiveLock&) = delete;
  ExclusiveLock(ExclusiveLock&& o) noexcept { *this = std::move(o); }
  ExclusiveLock& operator=(ExclusiveLock&& o) noexcept {
    if (this != &o) {
#ifdef _WIN32
      handle = o.handle;
      o.handle = nullptr;
#else
      fd = o.fd;
      o.fd = -1;
#endif
    }
    return *this;
  }
  ~ExclusiveLock() { close(); }

  void close() {
#ifdef _WIN32
    (void)handle;
#else
    if (fd >= 0) {
      flock(fd, LOCK_UN);
      ::close(fd);
      fd = -1;
    }
#endif
  }
};

Result<ExclusiveLock> try_lock_existing(const std::filesystem::path& path) {
  ExclusiveLock lock;
#ifndef _WIN32
  lock.fd = ::open(path.c_str(), O_RDWR);
  if (lock.fd < 0) {
    return Result<ExclusiveLock>::Err("failed to open for lock: " + path.string());
  }
  if (flock(lock.fd, LOCK_EX | LOCK_NB) != 0) {
    return Result<ExclusiveLock>::Err("target is locked: " + path.string());
  }
#endif
  return Result<ExclusiveLock>::Ok(std::move(lock));
}

Status copy_file_bytes(const std::filesystem::path& from, const std::filesystem::path& to) {
  std::error_code ec;
  std::filesystem::create_directories(to.parent_path(), ec);
  std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
  if (ec) {
    return Status::Err("copy failed: " + from.string() + " -> " + to.string() + ": " + ec.message());
  }
  return Status::Ok();
}

void rollback(const ContentRoots& roots, const std::vector<JournalStep>& steps) {
  std::error_code ec;
  for (auto it = steps.rbegin(); it != steps.rend(); ++it) {
    auto dest = roots.overlay_path(it->path);
    auto bak = roots.patch_dir() / ".updater" / "bak" / it->path;
    if (it->created) {
      std::filesystem::remove(dest, ec);
    }
    if (it->had_backup) {
      std::filesystem::create_directories(dest.parent_path(), ec);
      std::filesystem::rename(bak, dest, ec);
    }
  }
}

}  // namespace

Result<ApplyResult> apply_plan(const ContentRoots& roots,
                               const PatchPlan& plan,
                               const ApplyAssets& assets) {
  ApplyResult result;
  std::error_code ec;
  auto tmp_root = roots.patch_dir() / ".updater" / "tmp";
  auto bak_root = roots.patch_dir() / ".updater" / "bak";
  std::filesystem::create_directories(tmp_root, ec);
  std::filesystem::create_directories(bak_root, ec);

  std::vector<JournalStep> steps;
  std::vector<ExclusiveLock> locks;

  auto fail = [&](std::string msg) -> Result<ApplyResult> {
    rollback(roots, steps);
    return Result<ApplyResult>::Err(std::move(msg));
  };

  for (const auto& op : plan.ops) {
    auto safe = normalize_rel_path(op.path);
    if (!safe) {
      return fail("unsafe path in plan: " + op.path);
    }
    if (*safe != op.path) {
      return fail("path is not normalized: " + op.path);
    }
    if (op.type == OpType::Keep) {
      continue;
    }

    auto dest = roots.overlay_path(op.path);
    auto tmp = tmp_root / op.path;
    auto bak = bak_root / op.path;

    if (op.type == OpType::Delete) {
      if (std::filesystem::exists(dest, ec)) {
        auto locked = try_lock_existing(dest);
        if (!locked) {
          result.needs_restart = true;
          return fail(locked.error);
        }
        locks.push_back(std::move(*locked));
        std::filesystem::create_directories(bak.parent_path(), ec);
        std::filesystem::rename(dest, bak, ec);
        if (ec) {
          return fail("delete rename failed: " + dest.string());
        }
        steps.push_back(JournalStep{op.path, false, true});
      }
      continue;
    }

    if (std::filesystem::exists(dest, ec)) {
      auto locked = try_lock_existing(dest);
      if (!locked) {
        result.needs_restart = true;
        return fail(locked.error);
      }
      locks.push_back(std::move(*locked));
    }

    if (op.type == OpType::Hdiff) {
      auto dit = assets.deltas.find(op.path);
      if (dit == assets.deltas.end()) {
        return fail("missing delta for " + op.path);
      }
      auto old_path = roots.resolve_existing(op.path);
      if (!old_path) {
        return fail("hdiff missing old file: " + op.path);
      }
      auto st = patch_files(*old_path, dit->second, tmp, op.new_size, op.new_blake3);
      if (!st) {
        return fail(st.error);
      }
    } else if (op.type == OpType::Replace || op.type == OpType::Add) {
      auto fit = assets.full_files.find(op.path);
      if (fit == assets.full_files.end()) {
        return fail("missing full file for " + op.path);
      }
      auto st = copy_file_bytes(fit->second, tmp);
      if (!st) {
        return fail(st.error);
      }
      auto digest = hash_file(tmp);
      if (!digest) {
        return fail(digest.error);
      }
      if (*digest != op.new_blake3) {
        return fail("full file hash mismatch: " + op.path);
      }
    } else {
      return fail("unknown op");
    }

    JournalStep step;
    step.path = op.path;
    if (std::filesystem::exists(dest, ec)) {
      std::filesystem::create_directories(bak.parent_path(), ec);
      std::filesystem::rename(dest, bak, ec);
      if (ec) {
        return fail("backup rename failed: " + dest.string());
      }
      step.had_backup = true;
    } else {
      step.created = true;
    }
    std::filesystem::create_directories(dest.parent_path(), ec);
    std::filesystem::rename(tmp, dest, ec);
    if (ec) {
      if (step.had_backup) {
        std::filesystem::rename(bak, dest, ec);
      }
      return fail("commit rename failed: " + dest.string());
    }
    steps.push_back(std::move(step));
  }

  locks.clear();
  std::filesystem::remove_all(bak_root, ec);
  std::filesystem::remove_all(tmp_root, ec);
  return Result<ApplyResult>::Ok(std::move(result));
}

}  // namespace updater
