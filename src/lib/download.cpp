#include "download.hpp"

#include <cstdio>
#include <fstream>
#include <vector>

#include <curl/curl.h>

namespace updater {
namespace {

struct CurlGlobal {
  CurlGlobal() { curl_global_init(CURL_GLOBAL_DEFAULT); }
  ~CurlGlobal() { curl_global_cleanup(); }
};

void ensure_curl() {
  static CurlGlobal g;
}

size_t write_string(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* s = static_cast<std::string*>(userdata);
  s->append(ptr, size * nmemb);
  return size * nmemb;
}

size_t write_file(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* f = static_cast<std::FILE*>(userdata);
  return std::fwrite(ptr, size, nmemb, f);
}

int xfer(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
  auto* cb = static_cast<DownloadProgress*>(clientp);
  if (cb && *cb) {
    (*cb)(static_cast<std::uint64_t>(dlnow), static_cast<std::uint64_t>(dltotal));
  }
  return 0;
}

}  // namespace

Result<std::string> CurlDownloader::get_text(const std::string& url) {
  ensure_curl();
  std::string body;
  auto* curl = curl_easy_init();
  if (!curl) {
    return Result<std::string>::Err("curl_easy_init failed");
  }
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_string);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "simple-updater/0.1");
  auto rc = curl_easy_perform(curl);
  long code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(curl);
  if (rc != CURLE_OK) {
    return Result<std::string>::Err(std::string("download failed: ") + curl_easy_strerror(rc));
  }
  if (code != 200) {
    return Result<std::string>::Err("http " + std::to_string(code) + " for " + url);
  }
  return Result<std::string>::Ok(std::move(body));
}

Status CurlDownloader::get_file(const std::string& url,
                                const std::filesystem::path& dest,
                                bool resume,
                                DownloadProgress progress) {
  ensure_curl();
  std::filesystem::create_directories(dest.parent_path());
  curl_off_t offset = 0;
  const char* mode = "wb";
  if (resume) {
    std::error_code ec;
    auto sz = std::filesystem::file_size(dest, ec);
    if (!ec && sz > 0) {
      offset = static_cast<curl_off_t>(sz);
      mode = "ab";
    }
  }
  std::FILE* f = std::fopen(dest.string().c_str(), mode);
  if (!f) {
    return Status::Err("failed to open " + dest.string());
  }
  auto* curl = curl_easy_init();
  if (!curl) {
    std::fclose(f);
    return Status::Err("curl_easy_init failed");
  }
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "simple-updater/0.1");
  if (offset > 0) {
    curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, offset);
  }
  if (progress) {
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xfer);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &progress);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  }
  auto rc = curl_easy_perform(curl);
  long code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(curl);
  std::fclose(f);
  if ((rc == CURLE_RANGE_ERROR || code == 200) && offset > 0) {
    return get_file(url, dest, false, progress);
  }
  if (rc != CURLE_OK) {
    return Status::Err(std::string("download failed: ") + curl_easy_strerror(rc));
  }
  if (code != 200 && code != 206) {
    return Status::Err("http " + std::to_string(code) + " for " + url);
  }
  return Status::Ok();
}

}  // namespace updater
