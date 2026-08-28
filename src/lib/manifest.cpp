#include "manifest.hpp"

#include <set>

#include "nlohmann/json.hpp"
#include "path_safety.hpp"

namespace updater {
namespace {

const char* kind_name(FileKind kind) {
  switch (kind) {
    case FileKind::Pak:
      return "pak";
    case FileKind::IoStore:
      return "iostore";
    case FileKind::Shader:
      return "shader";
    case FileKind::Movie:
      return "movie";
    case FileKind::Other:
      return "other";
  }
  return "other";
}

Result<FileKind> kind_from_name(std::string_view name) {
  if (name.empty() || name == "other") return Result<FileKind>::Ok(FileKind::Other);
  if (name == "pak") return Result<FileKind>::Ok(FileKind::Pak);
  if (name == "iostore") return Result<FileKind>::Ok(FileKind::IoStore);
  if (name == "shader") return Result<FileKind>::Ok(FileKind::Shader);
  if (name == "movie") return Result<FileKind>::Ok(FileKind::Movie);
  return Result<FileKind>::Err("unknown file kind: " + std::string(name));
}

}  // namespace

Manifest manifest_from_inventory(const Inventory& inv,
                                 std::string version,
                                 std::string platform,
                                 std::string channel) {
  Manifest m;
  m.format = 1;
  m.version = std::move(version);
  m.platform = std::move(platform);
  m.channel = std::move(channel);
  m.files = inv.files;
  return m;
}

std::string manifest_to_json(const Manifest& m) {
  nlohmann::json files = nlohmann::json::array();
  for (const auto& f : m.files) {
    files.push_back({
        {"path", f.path},
        {"size", f.size},
        {"blake3", to_hex(f.blake3)},
        {"kind", kind_name(f.kind)},
        {"required", true},
    });
  }
  nlohmann::json j = {
      {"format", m.format},
      {"version", m.version},
      {"channel", m.channel},
      {"platform", m.platform},
      {"created_unix", m.created_unix},
      {"files", std::move(files)},
  };
  return j.dump(2) + "\n";
}

Result<Manifest> manifest_from_json(std::string_view json_text) {
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(json_text);
  } catch (const nlohmann::json::exception& ex) {
    return Result<Manifest>::Err(std::string("manifest json: ") + ex.what());
  }
  if (!j.is_object()) {
    return Result<Manifest>::Err("manifest must be an object");
  }

  Manifest m;
  m.format = j.value("format", 0);
  if (m.format != 1) {
    return Result<Manifest>::Err("unsupported manifest format");
  }
  m.version = j.value("version", "");
  m.channel = j.value("channel", "");
  m.platform = j.value("platform", "");
  m.created_unix = j.value("created_unix", static_cast<std::int64_t>(0));

  if (!j.contains("files") || !j["files"].is_array()) {
    return Result<Manifest>::Err("manifest missing files array");
  }

  std::set<std::string> seen;
  for (const auto& item : j["files"]) {
    if (!item.is_object()) {
      return Result<Manifest>::Err("file entry is not an object");
    }
    FileEntry e;
    auto path = item.value("path", "");
    auto normalized = normalize_rel_path(path);
    if (!normalized) {
      return Result<Manifest>::Err("unsafe file path: " + path + " (" + normalized.error + ")");
    }
    e.path = std::move(*normalized);
    if (!seen.insert(e.path).second) {
      return Result<Manifest>::Err("duplicate path: " + e.path);
    }
    e.size = item.value("size", static_cast<std::uint64_t>(0));
    auto hex = item.value("blake3", "");
    auto digest = from_hex(hex);
    if (!digest) {
      return Result<Manifest>::Err("bad blake3 for " + e.path + ": " + digest.error);
    }
    e.blake3 = *digest;
    auto kind = kind_from_name(item.value("kind", "other"));
    if (!kind) {
      return Result<Manifest>::Err(kind.error);
    }
    e.kind = *kind;
    m.files.push_back(std::move(e));
  }
  return Result<Manifest>::Ok(std::move(m));
}

}  // namespace updater
