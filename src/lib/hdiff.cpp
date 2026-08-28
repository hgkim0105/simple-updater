#include "hdiff.hpp"

#include <fstream>

#include "libHDiffPatch/HDiff/diff.h"
#include "libHDiffPatch/HPatch/patch.h"
#include "thresholds.hpp"

namespace updater {
namespace {

Result<std::vector<std::uint8_t>> read_all(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return Result<std::vector<std::uint8_t>>::Err("failed to read " + path.string());
  }
  in.seekg(0, std::ios::end);
  auto n = in.tellg();
  in.seekg(0);
  std::vector<std::uint8_t> buf(static_cast<std::size_t>(n));
  if (n > 0) {
    in.read(reinterpret_cast<char*>(buf.data()), n);
    if (!in) {
      return Result<std::vector<std::uint8_t>>::Err("short read " + path.string());
    }
  }
  return Result<std::vector<std::uint8_t>>::Ok(std::move(buf));
}

Status write_all(const std::filesystem::path& path, const std::uint8_t* data, std::size_t n) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return Status::Err("failed to write " + path.string());
  }
  out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
  if (!out) {
    return Status::Err("failed to write " + path.string());
  }
  return Status::Ok();
}

}  // namespace

Result<DiffResult> diff_bytes(const std::uint8_t* old_data, std::size_t old_size,
                              const std::uint8_t* new_data, std::size_t new_size) {
  try {
    std::vector<unsigned char> delta;
    create_diff(new_data, new_data + new_size, old_data, old_data + old_size, delta, 4, false, 1);
    DiffResult r;
    r.delta.assign(delta.begin(), delta.end());
    r.use_replace = (new_size > 0) && (static_cast<double>(r.delta.size()) >=
                                       static_cast<double>(new_size) * kDeltaWasteRatio);
    return Result<DiffResult>::Ok(std::move(r));
  } catch (const std::exception& ex) {
    return Result<DiffResult>::Err(std::string("hdiff failed: ") + ex.what());
  }
}

Result<std::vector<std::uint8_t>> patch_bytes(const std::uint8_t* old_data, std::size_t old_size,
                                              const std::uint8_t* delta, std::size_t delta_size,
                                              std::size_t new_size) {
  std::vector<std::uint8_t> out(new_size);
  auto ok = patch(out.data(), out.data() + out.size(), old_data, old_data + old_size, delta,
                  delta + delta_size);
  if (!ok) {
    return Result<std::vector<std::uint8_t>>::Err("hpatch failed");
  }
  return Result<std::vector<std::uint8_t>>::Ok(std::move(out));
}

Result<DiffResult> diff_files(const std::filesystem::path& old_path,
                              const std::filesystem::path& new_path) {
  auto oldb = read_all(old_path);
  if (!oldb) return Result<DiffResult>::Err(oldb.error);
  auto newb = read_all(new_path);
  if (!newb) return Result<DiffResult>::Err(newb.error);
  return diff_bytes(oldb->data(), oldb->size(), newb->data(), newb->size());
}

Status patch_files(const std::filesystem::path& old_path,
                   const std::filesystem::path& delta_path,
                   const std::filesystem::path& out_path,
                   std::uint64_t new_size,
                   const Blake3& expected) {
  auto oldb = read_all(old_path);
  if (!oldb) return Status::Err(oldb.error);
  auto delta = read_all(delta_path);
  if (!delta) return Status::Err(delta.error);
  auto patched = patch_bytes(oldb->data(), oldb->size(), delta->data(), delta->size(),
                             static_cast<std::size_t>(new_size));
  if (!patched) return Status::Err(patched.error);
  if (hash_bytes(patched->data(), patched->size()) != expected) {
    return Status::Err("patched file hash mismatch: " + out_path.string());
  }
  return write_all(out_path, patched->data(), patched->size());
}

}  // namespace updater
