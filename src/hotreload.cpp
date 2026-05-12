#include "hotreload.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <system_error>
#include <lua.h>
#include <lauxlib.h>

namespace fs = std::filesystem;

// ───────────────────────────────────────────────────────────────────────────
// Platform headers
// ───────────────────────────────────────────────────────────────────────────
#if defined(__APPLE__)
#  include <sys/event.h>
#  include <sys/time.h>
#  include <fcntl.h>
#  include <unistd.h>
#elif defined(__linux__)
#  include <sys/inotify.h>
#  include <poll.h>
#  include <unistd.h>
#else
#  error "FileWatcher: only macOS (kqueue) and Linux (inotify) are supported"
#endif

// ───────────────────────────────────────────────────────────────────────────
// FileWatcher implementation
// ───────────────────────────────────────────────────────────────────────────

FileWatcher::FileWatcher() = default;

FileWatcher::~FileWatcher() {
    running_ = false;
    if (thread_.joinable())
        thread_.join();
}

void FileWatcher::watch(const std::string& path) {
    std::error_code ec;
    std::string abs = fs::absolute(path, ec).string();
    if (ec) {
        std::cerr << "FileWatcher: cannot resolve '" << path << "': "
                  << ec.message() << std::endl;
        return;
    }
    {
        std::lock_guard lock(mutex_);
        // Deduplicate
        if (abs_to_rel_.count(abs)) {
            abs_to_rel_[abs] = path;
            return;
        }
        pending_watch_.push_back({abs, path});
    }
    if (!running_.exchange(true))
        thread_ = std::thread(&FileWatcher::threadLoop, this);
}

void FileWatcher::unwatch(const std::string& path) {
    std::error_code ec;
    std::string abs = fs::absolute(path, ec).string();
    if (ec) return;
    std::lock_guard lock(mutex_);
    pending_unwatch_.push_back(std::move(abs));
}

bool FileWatcher::poll(std::string& out) {
    std::lock_guard lock(mutex_);
    if (changed_.empty()) return false;
    out = std::move(changed_.back());
    changed_.pop_back();
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════
// Background thread
// ═══════════════════════════════════════════════════════════════════════════
//
// Both backends handle the atomic-save pattern (write temp → rename over
// original) which changes the inode.  When that happens:
//
//   1. The OS tells us the file was deleted/replaced  (NOTE_DELETE /
//      IN_DELETE_SELF).
//   2. We close the old handle, mark the file as stale (fd = -1).
//   3. On subsequent loop iterations we try to re-open the path.
//   4. When re-open succeeds, we push the path to changed_ so the main
//      thread knows the content changed.
//
// This way a delete + recreate (or plain delete) never crashes anything.
// If the file stays gone, the watch entry just sits at fd = -1 and gets
// re-established automatically when the file reappears.
//
// ═══════════════════════════════════════════════════════════════════════════

#if defined(__APPLE__)
// ───────────────────────────────────────────────────────────────────────────
// macOS  —  kqueue  (EVFILT_VNODE / NOTE_WRITE | NOTE_DELETE)
// ───────────────────────────────────────────────────────────────────────────
void FileWatcher::threadLoop() {
    int kq = kqueue();
    if (kq < 0) {
        perror("FileWatcher: kqueue");
        return;
    }
    // Ensure the kqueue fd is closed on exec so the restarted process
    // doesn't inherit a stale fd.
    fcntl(kq, F_SETFD, FD_CLOEXEC);

    while (running_) {
        // ── Process pending watch/unwatch operations ──
        {
            std::lock_guard lock(mutex_);
            for (auto& pw : pending_watch_) {
                if (fd_by_abs_.count(pw.abs) && fd_by_abs_[pw.abs] >= 0)
                    continue;
                int fd = ::open(pw.abs.c_str(), O_EVTONLY);
                if (fd >= 0)
                    fcntl(fd, F_SETFD, FD_CLOEXEC);
                if (fd < 0) {
                    fd_by_abs_[pw.abs]  = -1;
                    abs_to_rel_[pw.abs] = pw.rel;
                    continue;
                }
                struct kevent ev;
                EV_SET(&ev, fd, EVFILT_VNODE,
                       EV_ADD | EV_CLEAR, NOTE_WRITE | NOTE_DELETE, 0, nullptr);
                if (kevent(kq, &ev, 1, nullptr, 0, nullptr) < 0) {
                    std::cerr << "FileWatcher: kevent add: "
                              << strerror(errno) << std::endl;
                    ::close(fd);
                    fd_by_abs_[pw.abs]  = -1;
                    abs_to_rel_[pw.abs] = pw.rel;
                    continue;
                }
                fd_by_abs_[pw.abs]  = fd;
                abs_to_rel_[pw.abs] = pw.rel;
            }
            pending_watch_.clear();

            for (auto& abs : pending_unwatch_) {
                auto it = fd_by_abs_.find(abs);
                if (it != fd_by_abs_.end()) {
                    if (it->second >= 0) ::close(it->second);
                    fd_by_abs_.erase(it);
                    abs_to_rel_.erase(abs);
                }
            }
            pending_unwatch_.clear();
        }

        // ── Retry stale watches (fd = -1) ──
        for (auto& [abs, fd] : fd_by_abs_) {
            if (fd >= 0) continue;
            int new_fd = ::open(abs.c_str(), O_EVTONLY);
            if (new_fd >= 0)
                fcntl(new_fd, F_SETFD, FD_CLOEXEC);
            if (new_fd >= 0) {
                struct kevent ev;
                EV_SET(&ev, new_fd, EVFILT_VNODE,
                       EV_ADD | EV_CLEAR, NOTE_WRITE | NOTE_DELETE, 0, nullptr);
                if (kevent(kq, &ev, 1, nullptr, 0, nullptr) == 0) {
                    fd = new_fd;
                    // Atomic replace — content definitely changed
                    {
                        std::lock_guard lock(mutex_);
                        auto it = abs_to_rel_.find(abs);
                        if (it != abs_to_rel_.end())
                            changed_.push_back(it->second);
                    }
                } else {
                    ::close(new_fd);
                }
            }
        }

        // ── Block until an event or 100 ms timeout ──
        struct timespec ts = {0, 100 * 1000 * 1000};
        struct kevent ev;
        int n = kevent(kq, nullptr, 0, &ev, 1, &ts);

        if (n > 0) {
            int fd = static_cast<int>(ev.ident);

            if (ev.fflags & NOTE_DELETE) {
                // File was unlinked (atomic save or plain delete).
                // Close old fd, mark as stale so the retry loop above
                // will re-open when the file reappears.
                ::close(fd);
                for (auto& [abs, f] : fd_by_abs_) {
                    if (f == fd) {
                        f = -1;
                        break;
                    }
                }
            }

            if (ev.fflags & NOTE_WRITE) {
                for (auto& [abs, f] : fd_by_abs_) {
                    if (f == fd) {
                        std::lock_guard lock(mutex_);
                        auto it = abs_to_rel_.find(abs);
                        if (it != abs_to_rel_.end())
                            changed_.push_back(it->second);
                        break;
                    }
                }
            }
        }
    }

    // Thread exit — close everything
    for (auto& [abs, fd] : fd_by_abs_) {
        if (fd >= 0) ::close(fd);
    }
    ::close(kq);
}

#elif defined(__linux__)
// ───────────────────────────────────────────────────────────────────────────
// Linux  —  inotify
// ───────────────────────────────────────────────────────────────────────────
void FileWatcher::threadLoop() {
    int inotify_fd = inotify_init();
    if (inotify_fd < 0) {
        perror("FileWatcher: inotify_init");
        return;
    }

    while (running_) {
        // ── Process pending watch/unwatch operations ──
        {
            std::lock_guard lock(mutex_);
            for (auto& pw : pending_watch_) {
                if (fd_by_abs_.count(pw.abs) && fd_by_abs_[pw.abs] >= 0)
                    continue;
                int wd = inotify_add_watch(inotify_fd, pw.abs.c_str(),
                                           IN_MODIFY | IN_DELETE_SELF);
                if (wd < 0) {
                    // File doesn't exist yet — queue with fd = -1
                    fd_by_abs_[pw.abs]  = -1;
                    abs_to_rel_[pw.abs] = pw.rel;
                    continue;
                }
                fd_by_abs_[pw.abs]  = wd;
                abs_to_rel_[pw.abs] = pw.rel;
            }
            pending_watch_.clear();

            for (auto& abs : pending_unwatch_) {
                auto it = fd_by_abs_.find(abs);
                if (it != fd_by_abs_.end()) {
                    if (it->second >= 0)
                        inotify_rm_watch(inotify_fd, it->second);
                    fd_by_abs_.erase(it);
                    abs_to_rel_.erase(abs);
                }
            }
            pending_unwatch_.clear();
        }

        // ── Retry stale watches ──
        for (auto& [abs, wd] : fd_by_abs_) {
            if (wd >= 0) continue;
            int new_wd = inotify_add_watch(inotify_fd, abs.c_str(),
                                           IN_MODIFY | IN_DELETE_SELF);
            if (new_wd >= 0) {
                wd = new_wd;
                // Re-appeared — content likely changed
                {
                    std::lock_guard lock(mutex_);
                    auto it = abs_to_rel_.find(abs);
                    if (it != abs_to_rel_.end())
                        changed_.push_back(it->second);
                }
            }
        }

        // ── Poll with 100 ms timeout ──
        struct pollfd pfd = {inotify_fd, POLLIN, 0};
        int ret = poll(&pfd, 1, 100);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ret == 0) continue;

        // ── Read all pending inotify events ──
        char buf[4096];
        int len = read(inotify_fd, buf, sizeof(buf));
        if (len < 0) {
            if (errno == EINTR) continue;
            break;
        }

        int i = 0;
        while (i < len) {
            auto* ev = reinterpret_cast<struct inotify_event*>(buf + i);
            i += static_cast<int>(sizeof(struct inotify_event) + ev->len);

            // Find which abs path this wd belongs to
            std::string abs;
            for (auto& [a, w] : fd_by_abs_) {
                if (w == ev->wd) { abs = a; break; }
            }
            if (abs.empty()) continue;

            if (ev->mask & IN_DELETE_SELF) {
                // Watch was auto-removed by inotify.  Mark stale.
                for (auto& [a, w] : fd_by_abs_) {
                    if (a == abs) { w = -1; break; }
                }
                continue;
            }

            if (ev->mask & IN_MODIFY) {
                std::lock_guard lock(mutex_);
                auto it = abs_to_rel_.find(abs);
                if (it != abs_to_rel_.end())
                    changed_.push_back(it->second);
            }
        }
    }

    ::close(inotify_fd);
}

#endif // platform dispatch

// ── Global singleton ──────────────────────────────────────────────────────
FileWatcher g_file_watcher;

// ── Hot-restart flag ─────────────────────────────────────────────────────
bool g_hot_restart_pending = false;

// ── Lua-callable file-watching functions ─────────────────────────────────
// Only active in Debug builds — no-ops in Release.

#ifndef NDEBUG

static int l_love_add_watch(lua_State *L) {
  const char *path = luaL_checkstring(L, 1);
  g_file_watcher.watch(path);
  return 0;
}

static int l_love_on_file_changed(lua_State *L) {
  const char *path = luaL_checkstring(L, 1);
  std::cout << "\xF0\x9F\x94\x84 " << path << " \u2014 restarting\n";
  lua_pushboolean(L, 1);
  lua_setglobal(L, "_love_restart");
  return 0;
}

#else

static int l_love_add_watch(lua_State *L) { (void)L; return 0; }
static int l_love_on_file_changed(lua_State *L) { (void)L; return 0; }

#endif

void hotreload_register_lua_functions(lua_State *L) {
  lua_pushcfunction(L, l_love_add_watch);
  lua_setglobal(L, "_love_add_watch");

  lua_pushcfunction(L, l_love_on_file_changed);
  lua_setglobal(L, "_love_on_file_changed");
}
