/*
 * PLEROMA RENDER WORKER -- Latest-only fractal render coordinator.
 *
 * Every request is an immutable value snapshot. A newer epoch replaces queued
 * work and cooperatively cancels the in-flight render. The owned QThread is
 * joined without a timeout before destruction.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */
#pragma once

#include "pleroma_types.h"

#include <QColor>
#include <QImage>
#include <QObject>
#include <QString>
#include <QThread>
#include <QtGlobal>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace pleroma {

struct RenderRequest {
    quint64 epoch = 0;
    FractalType type = FractalType::MANDELBROT;
    double xMin = -2.5;
    double xMax = 1.0;
    double yMin = -1.25;
    double yMax = 1.25;
    int width = 0;
    int height = 0;
    int maxIter = 256;
    int aaLevel = 1;
    double p1 = 0.0;
    double p2 = 0.0;
    double hueShift = 0.0;
    QColor background{0, 0, 0};
};

enum class RenderStatus : quint8 {
    Success,
    Cancelled,
    InvalidRequest,
    Failed,
};

struct RenderResult {
    quint64 epoch = 0;
    RenderStatus status = RenderStatus::Failed;
    QImage image;
    QString error;
};

/* Production render operation. It validates every dimension, viewport, and
   allocation-driving value before entering the compute pipeline. */
RenderResult renderRequest(const RenderRequest &request,
                           const std::atomic_bool &cancellation);

// Single-worker, single-entry numerical cache. Color-only requests remap the
// same escape field; navigation, geometry and every compute parameter key it.
// At most 64 MiB is retained, independently of the maximum render allocation.
class EscapeFieldCache final {
public:
    explicit EscapeFieldCache(size_t maxCachedPixels = 8ULL * 1024ULL * 1024ULL);
    RenderResult render(const RenderRequest &request,
                        const std::atomic_bool &cancellation);
private:
    friend struct EscapeFieldCacheProbe;
    size_t m_maxCachedPixels;
    std::optional<RenderRequest> m_key;
    std::vector<double> m_escape;
    quint64 m_computations = 0;
    quint64 m_hits = 0;
};

class RenderWorker final : public QThread {
    Q_OBJECT
public:
    using CancellationFlag = std::atomic_bool;
    using Operation =
        std::function<RenderResult(const RenderRequest&, const CancellationFlag&)>;

    explicit RenderWorker(Operation operation = {}, QObject *parent = nullptr);
    ~RenderWorker() override;

    RenderWorker(const RenderWorker&) = delete;
    RenderWorker& operator=(const RenderWorker&) = delete;

    /* Returns the assigned monotonically increasing epoch, or zero once
       shutdown has begun. */
    quint64 submit(RenderRequest request);

    /* Invalidates queued/in-flight output immediately, without starting a
       replacement render. Used while the UI debounce timer is active. */
    quint64 invalidate();

    /* Cooperative stop followed by an unbounded terminal join. Idempotent. */
    void shutdown();

    quint64 latestEpoch() const noexcept;
    static bool ownsEpoch(quint64 completed, quint64 latest) noexcept;

    /* Test/diagnostic observation only; teardown never relies on this bound. */
    bool waitUntilIdle(std::chrono::milliseconds timeout);

signals:
    void resultReady(pleroma::RenderResult result);

protected:
    void run() override;

private:
    quint64 nextEpochLocked() noexcept;

    Operation m_operation;
    mutable std::mutex m_mutex;
    std::condition_variable m_ready;
    std::condition_variable m_idle;
    std::optional<RenderRequest> m_pending;
    std::shared_ptr<CancellationFlag> m_runningCancellation;
    quint64 m_nextEpoch = 0;
    std::atomic<quint64> m_latestEpoch{0};
    bool m_running = false;
    bool m_stopping = false;
};

} // namespace pleroma

Q_DECLARE_METATYPE(pleroma::RenderResult)

