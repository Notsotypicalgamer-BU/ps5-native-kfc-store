#include "store_app_registry.hpp"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace homebrew_tab {
namespace {
// Verified against SharpProspero's interop layer:
//   int sceAppInstUtilInitialize(void);
//   int sceAppInstUtilAppExists(const char *titleId, int *pExists);
// The *GetAppInstallStatus* family has no verified prototype and aborts
// ShellUI when called, so it is deliberately not used here.
extern "C" int sceAppInstUtilInitialize(void);
extern "C" int sceAppInstUtilAppExists(const char *title_id, int *exists);


// Declared directly: the payload SDK ships libSceAppInstUtil without headers.

struct Entry {
  std::string title_id;
  std::string path;
  int status;   // reserved; registration query is unsafe, left at 0
  bool has_app_json = false;
  bool has_app_crc = false;
  bool has_app_pkg = false;
};

const char *kRoots[] = {
    "/user/app",
    "/mnt/ext0/user/app",
    "/mnt/ext1/user/app",
    "/mnt/ext2/user/app",
};

bool looks_like_title_id(const char *name) {
  // CUSA12345 / PPSA01234 / SLES50457
  if (!name || std::strlen(name) != 9) return false;
  for (int i = 0; i < 4; ++i)
    if (name[i] < 'A' || name[i] > 'Z') return false;
  for (int i = 4; i < 9; ++i)
    if (name[i] < '0' || name[i] > '9') return false;
  return true;
}

std::vector<Entry> scan_entries() {
  std::vector<Entry> out;
  for (const char *root : kRoots) {
    DIR *dir = opendir(root);
    if (!dir) continue;
    while (dirent *item = readdir(dir)) {
      if (!looks_like_title_id(item->d_name)) continue;
      Entry entry;
      entry.title_id = item->d_name;
      entry.path = std::string(root) + "/" + item->d_name;
      // Registration state via the documented API; filesystem flags are kept
      // as a cross-check.
      static const int init_rc = sceAppInstUtilInitialize();
      int exists = -1;
      const int rc = init_rc == 0 ?
          sceAppInstUtilAppExists(entry.title_id.c_str(), &exists) : init_rc;
      entry.status = rc == 0 ? (exists ? 1 : 0) : -1;
      struct stat st{};
      entry.has_app_json = stat((entry.path + "/app.json").c_str(), &st) == 0;
      entry.has_app_crc = stat((entry.path + "/app.crc").c_str(), &st) == 0;
      entry.has_app_pkg = stat((entry.path + "/app.pkg").c_str(), &st) == 0;
      out.push_back(std::move(entry));
    }
    closedir(dir);
  }
  return out;
}

std::string json_escape(const std::string &value) {
  std::string out;
  out.reserve(value.size() + 8);
  for (char ch : value) {
    if (ch == '"' || ch == '\\') out.push_back('\\');
    out.push_back(ch);
  }
  return out;
}

}  // namespace

std::string store_app_registry_json() {

  const std::vector<Entry> entries = scan_entries();
  std::string json = "{\"count\":" + std::to_string(entries.size()) +
                     ",\"entries\":[";
  bool first = true;
  for (const Entry &entry : entries) {
    if (!first) json.push_back(',');
    first = false;
    json += "{\"titleId\":\"" + json_escape(entry.title_id) +
            "\",\"path\":\"" + json_escape(entry.path) +
            "\",\"status\":" + std::to_string(entry.status) +
            ",\"appJson\":" + (entry.has_app_json ? "true" : "false") +
            ",\"appCrc\":" + (entry.has_app_crc ? "true" : "false") +
            ",\"appPkg\":" + (entry.has_app_pkg ? "true" : "false") + "}";
  }
  json += "]}";
  return json;
}

bool start_store_app_registry_listener(std::uint16_t port) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return false;
  int reuse = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
    close(fd);
    return false;
  }
  if (listen(fd, 8) != 0) {
    close(fd);
    return false;
  }

  std::thread([fd]() {
    for (;;) {
      const int client = accept(fd, nullptr, nullptr);
      if (client < 0) continue;
      char request[512]{};
      const ssize_t got = recv(client, request, sizeof(request) - 1, 0);
      if (got > 0) {
        std::string body;
        int code = 404;
        const char *status_text = "Not Found";
        if (std::strncmp(request, "GET /registry", 13) == 0) {
          body = store_app_registry_json();
          code = 200;
          status_text = "OK";
        } else {
          body = "{\"error\":\"not found\"}";
        }
        std::string response = "HTTP/1.1 " + std::to_string(code) + " " +
                               status_text +
                               "\r\nContent-Type: application/json\r\n"
                               "Content-Length: " +
                               std::to_string(body.size()) +
                               "\r\nConnection: close\r\n\r\n" + body;
        (void)send(client, response.data(), response.size(), 0);
      }
      close(client);
    }
  }).detach();
  return true;
}

}  // namespace homebrew_tab
