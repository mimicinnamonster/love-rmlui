#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// ───────────────────────────────────────────────────────────────────────────
// FileWatcher  —  event-driven file change detection
//
// Uses kqueue on macOS, inotify on Linux.  Both are zero-CPU-while-idle,
// sub-millisecond wake-on-save primitives.  The watcher runs in a single
// background thread.
//
// All public methods are safe to call from any thread.
// ───────────────────────────────────────────────────────────────────────────
class FileWatcher {
public:
    FileWatcher();
    ~FileWatcher();

    /// Start watching a file.  `path` can be relative or absolute — the
    /// original string is preserved inside and reported back through poll().
    /// The thread starts lazily on the first call.
    void watch(const std::string& path);

    /// Stop watching a file.  No-op if not currently watched.
    void unwatch(const std::string& path);

    /// Pop the next changed-file path (the same string passed to watch()).
    /// Returns false when the queue is empty.
    bool poll(std::string& out);

private:
    void threadLoop();

    std::thread thread_;
    std::atomic<bool> running_{false};

    std::mutex mutex_;

    // Internal state (accessed from both threads under mutex_)
    std::unordered_map<std::string, std::string> abs_to_rel_;  // abs → rel
    std::unordered_map<std::string, int>          fd_by_abs_;   // abs → fd/wd

    // Queue of relative paths (produced by thread, consumed by main thread)
    std::vector<std::string> changed_;

    // Operations queued from the main thread
    struct Pending { std::string abs; std::string rel; };
    std::vector<Pending>   pending_watch_;
    std::vector<std::string> pending_unwatch_;
};

/// Global FileWatcher instance, defined in hotreload.cpp.
extern FileWatcher g_file_watcher;
