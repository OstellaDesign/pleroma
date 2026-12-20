#pragma once

#include <QtGlobal>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace Armistice {

// One renderer, one replaceable preview, one protected export. The owner
// drains before releasing any state referenced by tasks. Completion runs on
// the worker thread. Check the generation again on delivery to the UI.
class LatestJob final {
public:
    using Flag = std::atomic_bool;
    struct Token {
        quint64 generation;
        std::shared_ptr<Flag> stop;
        bool cancelled() const noexcept { return stop->load(std::memory_order_acquire); }
    };
    using Task = std::function<void(const Token&)>;
    using Duration = std::chrono::milliseconds;

    LatestJob() : m_thread([this] { run(); }) {}
    LatestJob(const LatestJob&) = delete;
    LatestJob& operator=(const LatestJob&) = delete;
    ~LatestJob() { drain(); }

    // Optional final pass uses the same inputs and generation. The delay
    // is measured from submission, so a slow first pass adds no extra wait.
    quint64 submitPreview(Task task, Task finalPass = {}, Duration delay = Duration::zero()) {
        if (!task) return 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopping) return 0;
        m_preview = makeJob(std::move(task), std::move(finalPass), delay);
        m_latestPreview = m_preview.token.generation;
        cancelRunningPreview();
        m_ready.notify_one();
        return m_latestPreview.load();
    }

    quint64 submitExport(Task task) {
        if (!task) return 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopping || m_export.task || m_kind == Kind::Export) return 0;
        m_export = makeJob(std::move(task), {}, Duration::zero());
        m_latestExport = m_export.token.generation;
        cancelRunningPreview();
        m_ready.notify_one();
        return m_latestExport.load();
    }

    quint64 invalidatePreview() {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopping) return 0;
        m_latestPreview = next();
        m_preview = {};
        cancelRunningPreview();
        m_idle.notify_all();
        return m_latestPreview.load();
    }

    // Only an explicit cancel can remove an export. A queued export has
    // no running callback, so return its generation for terminal feedback.
    bool cancelCurrent(quint64* queuedExport = nullptr) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (queuedExport) *queuedExport = m_export.token.generation;
        if (m_stopping || idle()) return false;
        m_preview = {};
        m_export = {};
        m_latestPreview = next();
        if (m_active) m_active->store(true);
        m_ready.notify_one();
        m_idle.notify_all();
        return true;
    }

    // Terminal join by the owning thread, never a detached timeout.
    void drain() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_stopping) {
                m_stopping = true;
                m_latestPreview = next();
                m_latestExport = next();
                m_preview = {};
                m_export = {};
                if (m_active) m_active->store(true);
                m_ready.notify_one();
            }
        }
        if (m_thread.joinable()) m_thread.join();
    }

    quint64 latestPreview() const noexcept { return m_latestPreview.load(); }
    quint64 latestExport() const noexcept { return m_latestExport.load(); }
    bool isRunning() const noexcept { return m_running.load(); }
    bool waitUntilIdle(Duration timeout) {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_idle.wait_for(lock, timeout, [this] { return idle(); });
    }

private:
    using Clock = std::chrono::steady_clock;
    enum class Kind { Idle, Preview, Export };
    struct Job {
        Token token{};
        Task task, finalPass;
        Clock::time_point due{};
    };

    quint64 next() { if (++m_sequence == 0) ++m_sequence; return m_sequence; }
    Job makeJob(Task task, Task finalPass, Duration delay) {
        return {{next(), std::make_shared<Flag>(false)}, std::move(task),
                std::move(finalPass), Clock::now() + delay};
    }
    bool idle() const { return !m_active && !m_preview.task && !m_export.task; }
    void cancelRunningPreview() {
        if (m_kind == Kind::Preview) m_active->store(true);
    }

    void run() {
        std::unique_lock<std::mutex> lock(m_mutex);
        for (;;) {
            m_ready.wait(lock, [this] { return m_stopping || m_preview.task || m_export.task; });
            if (m_stopping) break;
            m_kind = m_export.task ? Kind::Export : Kind::Preview;
            Job job = std::exchange(m_export.task ? m_export : m_preview, Job{});
            m_active = job.token.stop;
            lock.unlock();
            try {
                job.task(job.token);
                if (job.finalPass && !job.token.cancelled()) {
                    std::unique_lock<std::mutex> delay(m_mutex);
                    m_ready.wait_until(delay, job.due, [&] { return job.token.cancelled(); });
                    delay.unlock();
                    if (!job.token.cancelled()) job.finalPass(job.token);
                }
            } catch (...) {
                // App adapters normally translate exceptions into failed results.
                qWarning("Unhandled exception in render job");
            }
            job = {}; // release task captures before waking idle observers
            lock.lock();
            m_active.reset();
            m_kind = Kind::Idle;
            m_idle.notify_all();
        }
        m_running = false;
        m_idle.notify_all();
    }

    std::mutex m_mutex;
    std::condition_variable m_ready, m_idle;
    Job m_preview, m_export;
    std::shared_ptr<Flag> m_active;
    Kind m_kind = Kind::Idle;
    quint64 m_sequence = 0;
    std::atomic<quint64> m_latestPreview{0}, m_latestExport{0};
    std::atomic_bool m_running{true};
    bool m_stopping = false;
    std::thread m_thread;
};
} // namespace Armistice
