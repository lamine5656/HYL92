/* Copyright (C) 2026 OnionHEN / LightningMods
 *
 * `plugins.ini` autoload, ported from nexHEN's per-title plugin feature onto
 * HyperHEN's plugin manager.
 *
 * File format (kept compatible with the lists nexHEN, etaHEN and GoldHEN use):
 *
 *   [DEFAULT]                 ; every launch
 *   HyperHEN-FPS              ; bare name is enough
 *   some-plugin = ?autoload   ; any value that is not off/false/0 works
 *
 *   [CUSA00001]               ; only when this Title ID starts
 *   another-plugin = 1
 *
 * A name is matched, in this order, against the plugin ID shown in the
 * Toolbox, the descriptor name, the file name and the file name without its
 * extension. Plugins already running are left alone, and nothing is stopped
 * when the game exits: a plugin shared by several titles keeps running.
 */
#include "plugin_title_autoload.hpp"

#include "plugin_manager_runtime.hpp"

#include <onion/log.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <new>
#include <pthread.h>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>

namespace onion::daemon::plugin_title_autoload {
namespace {

constexpr const char *kConfigPaths[] = {
    "/data/HyperHEN/plugins.ini",
    "/user/data/HyperHEN/plugins.ini",
};

/* A plugin list is a few hundred bytes; refuse to read anything absurd. */
constexpr std::size_t kMaxConfigBytes = 64 * 1024;

std::atomic<bool> g_busy{false};

std::string trim(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
    ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
    --end;
  return std::string(text.substr(begin, end - begin));
}

std::string lower(std::string text) {
  for (char &value : text)
    value = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
  return text;
}

std::string basename(std::string_view path) {
  const std::size_t slash = path.find_last_of('/');
  return std::string(slash == std::string_view::npos ? path
                                                     : path.substr(slash + 1));
}

std::string stem(std::string_view name) {
  const std::size_t dot = name.find_last_of('.');
  return std::string(dot == std::string_view::npos ? name
                                                    : name.substr(0, dot));
}

/* Empty value means the line itself lists the plugin, as the bare-name form
 * does. Anything else must not be a negative word. */
bool wanted_value(const std::string &value) {
  if (value.empty())
    return true;
  const std::string folded = lower(value);
  return folded != "0" && folded != "off" && folded != "false" &&
         folded != "no" && folded != "disabled";
}

bool in_scope(const std::string &section, std::string_view title_id) {
  if (section == "default" || section == "*")
    return true;
  return !title_id.empty() && section == lower(std::string(title_id));
}

bool read_text(const char *path, std::string *out) {
  const int descriptor = open(path, O_RDONLY);
  if (descriptor < 0)
    return false;

  char buffer[4096];
  bool ok = true;
  while (out->size() < kMaxConfigBytes) {
    const ssize_t count = read(descriptor, buffer, sizeof(buffer));
    if (count < 0) {
      ok = false;
      break;
    }
    if (count == 0)
      break;
    out->append(buffer, static_cast<std::size_t>(count));
  }
  close(descriptor);
  return ok;
}

/* One line of the file, without the trailing CR. */
void handle_line(const std::string &raw, std::string_view title_id,
                 bool *scoped, std::vector<std::string> *names) {
  const std::string text = trim(raw);
  if (text.empty() || text.front() == '#' || text.front() == ';')
    return;

  if (text.front() == '[' && text.back() == ']') {
    *scoped = in_scope(
        lower(trim(std::string_view(text).substr(1, text.size() - 2))),
        title_id);
    return;
  }
  if (!*scoped)
    return;

  std::string key = text;
  std::string value;
  const std::size_t equals = text.find('=');
  if (equals != std::string::npos) {
    key = trim(std::string_view(text).substr(0, equals));
    value = trim(std::string_view(text).substr(equals + 1));
  }
  if (!key.empty() && (key.front() == '?' || key.front() == '!'))
    key = trim(std::string_view(key).substr(1));
  if (key.empty() || !wanted_value(value))
    return;

  names->push_back(key);
}

/* First existing file wins: /data is the HyperHEN-owned copy, /user/data keeps
 * a user copy reachable when the first path is absent. */
bool collect(std::string_view title_id, std::vector<std::string> *names) {
  for (const char *path : kConfigPaths) {
    std::string text;
    if (!read_text(path, &text))
      continue;

    bool scoped = false;
    std::size_t begin = 0;
    while (begin < text.size()) {
      std::size_t end = text.find('\n', begin);
      if (end == std::string::npos)
        end = text.size();
      std::string line = text.substr(begin, end - begin);
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      handle_line(line, title_id, &scoped, names);
      begin = end + 1;
    }
    return true;
  }
  return false;
}

bool matches(const plugin::InventoryEntry &entry, const std::string &wanted) {
  const std::string target = lower(wanted);
  if (lower(entry.descriptor.plugin_id) == target)
    return true;
  if (!entry.descriptor.name.empty() && lower(entry.descriptor.name) == target)
    return true;
  const std::string file = lower(basename(entry.path));
  if (file == target)
    return true;
  const std::string bare = lower(stem(file));
  return !bare.empty() && bare == target;
}

std::size_t start_for(std::string_view title_id) {
  std::vector<std::string> names;
  if (!collect(title_id, &names) || names.empty())
    return 0;

  const std::vector<plugin::InventoryEntry> inventory = plugins::inventory();
  const std::string title(title_id);
  std::set<std::string> handled;
  std::size_t started = 0;

  for (const std::string &name : names) {
    for (const plugin::InventoryEntry &entry : inventory) {
      if (!matches(entry, name))
        continue;

      const std::string &id = entry.descriptor.plugin_id;
      if (id.empty() || handled.count(id) != 0)
        break;
      handled.insert(id);

      if (entry.running()) {
        LOG_INFO("[plugins.ini] %s already running for %s", id.c_str(),
                 title.c_str());
        break;
      }

      const plugin::OperationResult result = plugins::start_plugin(id);
      if (result.success) {
        ++started;
        LOG_INFO("[plugins.ini] started %s for %s", id.c_str(), title.c_str());
      } else {
        LOG_WARN("[plugins.ini] could not start %s for %s: %s", id.c_str(),
                 title.c_str(),
                 result.error.empty() ? "unknown error" : result.error.c_str());
      }
      break;
    }
  }
  return started;
}

void *autoload_thread(void *argument) noexcept {
  const std::unique_ptr<std::string> title(
      static_cast<std::string *>(argument));
  if (title) {
    const std::size_t started = start_for(*title);
    LOG_INFO("[plugins.ini] %s: started=%zu", title->c_str(), started);
  }
  g_busy.store(false);
  return nullptr;
}

} // namespace

std::size_t run_for_title(std::string_view title_id) noexcept {
  return start_for(title_id);
}

void on_big_app_started(std::string_view title_id) noexcept {
  if (title_id.empty())
    return;

  bool idle = false;
  if (!g_busy.compare_exchange_strong(idle, true)) {
    LOG_WARN("[plugins.ini] previous autoload still running; skipped %s",
             std::string(title_id).c_str());
    return;
  }

  std::unique_ptr<std::string> title(new (std::nothrow) std::string(title_id));
  if (!title) {
    g_busy.store(false);
    return;
  }

  pthread_t thread{};
  std::string *context = title.release();
  if (pthread_create(&thread, nullptr, &autoload_thread, context) != 0) {
    delete context;
    g_busy.store(false);
    LOG_ERROR("[plugins.ini] could not start the autoload thread");
    return;
  }
  (void)pthread_detach(thread);
}

} // namespace onion::daemon::plugin_title_autoload
