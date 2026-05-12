#pragma once

#ifndef NDEBUG
// Debug build — full file watcher with kqueue/inotify background thread.

#include <atomic>

struct lua_State;

#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// FileWatcher  —  event-driven file change detection
//
// Uses kqueue on macOS, inotify on Linux.  Both are zero-CPU-while-idle,
// sub-millisecond wake-on-save primitives.  The watcher runs in a single
// background thread.
//
// All public methods are safe to call from any thread.
class FileWatcher {
public:
    FileWatcher();
    ~FileWatcher();

    void watch(const std::string& path);
    void unwatch(const std::string& path);
    bool poll(std::string& out);

private:
    void threadLoop();

    std::thread thread_;
    std::atomic<bool> running_{false};

    std::mutex mutex_;

    std::unordered_map<std::string, std::string> abs_to_rel_;
    std::unordered_map<std::string, int>          fd_by_abs_;

    std::vector<std::string> changed_;

    struct Pending { std::string abs; std::string rel; };
    std::vector<Pending>   pending_watch_;
    std::vector<std::string> pending_unwatch_;
};

extern FileWatcher g_file_watcher;
extern bool g_hot_restart_pending;
void hotreload_register_lua_functions(lua_State *L);

#else
// Release build — everything compiles away to nothing.

#include <string>

struct lua_State;

struct FileWatcher {
    void watch(const std::string&) {}
    void unwatch(const std::string&) {}
    bool poll(std::string&) { return false; }
};

inline FileWatcher g_file_watcher;
inline constexpr bool g_hot_restart_pending = false;
inline void hotreload_register_lua_functions(lua_State*) {}

#endif

