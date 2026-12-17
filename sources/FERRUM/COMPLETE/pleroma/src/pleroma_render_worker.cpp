#include "pleroma_render_worker.h"

#include "pleroma_engine.h"
#include "pleroma_palette.h"

#include <QMetaType>

#include <cmath>
#include <algorithm>
#include <cstring>
#include <exception>
#include <limits>
#include <new>
#include <utility>

namespace pleroma {

namespace {

constexpr int kMaxRenderDimension = 16384;
constexpr size_t kMaxRenderPixels = 32ULL * 1024ULL * 1024ULL;
constexpr int kMaxIterations = 1000000;
constexpr int kMaxAaLevel = 16;

RenderResult terminalResult(const RenderRequest &request,
                            RenderStatus status,
                            QString error = {})
{
    RenderResult result;
    result.epoch = request.epoch;
    result.status = status;
    result.error = std::move(error);
    return result;
}

bool checkedPixelCount(const RenderRequest &request, size_t &pixelCount) noexcept
{
    if (request.width <= 0 || request.height <= 0 ||
        request.width > kMaxRenderDimension ||
        request.height > kMaxRenderDimension) {
        return false;
    }
    const size_t width = static_cast<size_t>(request.width);
    const size_t height = static_cast<size_t>(request.height);
    if (width > std::numeric_limits<size_t>::max() / height) return false;
    pixelCount = width * height;
    return pixelCount <= kMaxRenderPixels &&
           pixelCount <= std::numeric_limits<size_t>::max() / sizeof(double);
}

bool finiteRequest(const RenderRequest &request) noexcept
{
    return std::isfinite(request.xMin) && std::isfinite(request.xMax) &&
           std::isfinite(request.yMin) && std::isfinite(request.yMax) &&
           std::isfinite(request.p1) && std::isfinite(request.p2) &&
           std::isfinite(request.hueShift);
}

bool sameBits(double a, double b) noexcept
{
    // Preserve signed-zero distinctions in complex kernels/branch cuts too.
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

bool sameEscapeField(const RenderRequest &a, const RenderRequest &b) noexcept
{
    return a.type == b.type && sameBits(a.xMin, b.xMin) && sameBits(a.xMax, b.xMax) &&
           sameBits(a.yMin, b.yMin) && sameBits(a.yMax, b.yMax) &&
           a.width == b.width && a.height == b.height &&
           a.maxIter == b.maxIter && a.aaLevel == b.aaLevel &&
           sameBits(a.p1, b.p1) && sameBits(a.p2, b.p2);
}

} // namespace

RenderResult renderRequest(const RenderRequest &request,
                           const std::atomic_bool &cancellation)
{
    EscapeFieldCache uncached(0);
    return uncached.render(request, cancellation);
}

EscapeFieldCache::EscapeFieldCache(size_t maxCachedPixels)
    : m_maxCachedPixels(std::min<size_t>(maxCachedPixels, 8ULL * 1024ULL * 1024ULL))
{}

RenderResult EscapeFieldCache::render(const RenderRequest &request,
                                     const std::atomic_bool &cancellation)
{
    if (cancellation.load(std::memory_order_acquire)) {
        return terminalResult(request, RenderStatus::Cancelled);
    }

    const int type = static_cast<int>(request.type);
    if (type < 0 || type >= static_cast<int>(FractalType::NUM_FRACTALS)) {
        return terminalResult(request, RenderStatus::InvalidRequest,
                              QStringLiteral("unknown fractal type"));
    }

    size_t pixelCount = 0;
    if (!checkedPixelCount(request, pixelCount)) {
        return terminalResult(request, RenderStatus::InvalidRequest,
                              QStringLiteral("render geometry exceeds safe bounds"));
    }

    if (!finiteRequest(request) ||
        !(request.xMin < request.xMax) || !(request.yMin < request.yMax) ||
        !std::isfinite(request.xMax - request.xMin) ||
        !std::isfinite(request.yMax - request.yMin) ||
        std::fabs(request.xMax - request.xMin) >
            std::numeric_limits<double>::max() /
                static_cast<double>(request.width) ||
        std::fabs(request.yMax - request.yMin) >
            std::numeric_limits<double>::max() /
                static_cast<double>(request.height)) {
        return terminalResult(request, RenderStatus::InvalidRequest,
                              QStringLiteral("viewport and parameters must be finite and ordered"));
    }
    if (request.maxIter <= 0 || request.maxIter > kMaxIterations ||
        request.aaLevel <= 0 || request.aaLevel > kMaxAaLevel) {
        return terminalResult(request, RenderStatus::InvalidRequest,
                              QStringLiteral("iteration or antialiasing limit is invalid"));
    }
    if (!request.background.isValid()) {
        return terminalResult(request, RenderStatus::InvalidRequest,
                              QStringLiteral("background color is invalid"));
    }

    try {
        const bool cacheHit = m_key && sameEscapeField(*m_key, request);
        std::vector<double> computed;
        if (!cacheHit) {
            ++m_computations;
            computed = computeFractal(
                request.type, request.xMin, request.xMax,
                request.yMin, request.yMax, request.width, request.height,
                request.maxIter, request.p1, request.p2, request.aaLevel,
                &cancellation);
        } else {
            ++m_hits;
        }
        const auto &escape = cacheHit ? m_escape : computed;
        if (cancellation.load(std::memory_order_acquire)) {
            return terminalResult(request, RenderStatus::Cancelled);
        }
        if (escape.size() != pixelCount) {
            return terminalResult(request, RenderStatus::Failed,
                                  QStringLiteral("fractal computation produced no pixels"));
        }

        std::vector<float> lut = buildColormap(
            256, request.hueShift, request.background);
        if (lut.empty()) {
            return terminalResult(request, RenderStatus::Failed,
                                  QStringLiteral("colormap construction failed"));
        }

        QImage image = applyColormap(escape, request.width, request.height,
                                     lut, request.maxIter, &cancellation);
        if (cancellation.load(std::memory_order_acquire)) {
            return terminalResult(request, RenderStatus::Cancelled);
        }
        if (image.isNull() || image.width() != request.width ||
            image.height() != request.height) {
            return terminalResult(request, RenderStatus::Failed,
                                  QStringLiteral("image publication failed"));
        }

        RenderResult result;
        result.epoch = request.epoch;
        result.status = RenderStatus::Success;
        result.image = std::move(image);
        // Publish only complete successful fields. Cancelled work never replaces
        // a valid entry, and a cache hit still traverses the cancellable mapper.
        if (!cacheHit && pixelCount <= m_maxCachedPixels) {
            m_escape = std::move(computed);
            m_key = request;
        }
        return result;
    } catch (const std::bad_alloc&) {
        return terminalResult(request, RenderStatus::Failed,
                              QStringLiteral("render allocation failed"));
    } catch (const std::exception &exception) {
        return terminalResult(request, RenderStatus::Failed,
                              QString::fromUtf8(exception.what()));
    } catch (...) {
        return terminalResult(request, RenderStatus::Failed,
                              QStringLiteral("render failed unexpectedly"));
    }
}

RenderWorker::RenderWorker(Operation operation, QObject *parent)
    : QThread(parent)
    , m_operation(std::move(operation))
{
    qRegisterMetaType<pleroma::RenderResult>("pleroma::RenderResult");
    if (!m_operation) {
        auto cache = std::make_shared<EscapeFieldCache>();
        m_operation = [cache](const RenderRequest &request,
                              const CancellationFlag &cancellation) {
            return cache->render(request, cancellation);
        };
    }
    start();
}

RenderWorker::~RenderWorker()
{
    shutdown();
}

quint64 RenderWorker::nextEpochLocked() noexcept
{
    ++m_nextEpoch;
    if (m_nextEpoch == 0) ++m_nextEpoch;
    return m_nextEpoch;
}

quint64 RenderWorker::submit(RenderRequest request)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stopping) return 0;

    request.epoch = nextEpochLocked();
    const quint64 epoch = request.epoch;
    m_latestEpoch.store(epoch, std::memory_order_release);
    m_pending = std::move(request);
    if (m_runningCancellation) {
        m_runningCancellation->store(true, std::memory_order_release);
    }
    m_ready.notify_one();
    return epoch;
}

quint64 RenderWorker::invalidate()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stopping) return 0;

    const quint64 epoch = nextEpochLocked();
    m_latestEpoch.store(epoch, std::memory_order_release);
    m_pending.reset();
    if (m_runningCancellation) {
        m_runningCancellation->store(true, std::memory_order_release);
    }
    if (!m_running) m_idle.notify_all();
    return epoch;
}

void RenderWorker::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_stopping) {
            m_stopping = true;
            m_latestEpoch.store(nextEpochLocked(), std::memory_order_release);
            m_pending.reset();
            if (m_runningCancellation) {
                m_runningCancellation->store(true, std::memory_order_release);
            }
            m_ready.notify_all();
        }
    }

    /* A bounded wait only relocates the lifetime race. Every production loop
       polls cancellation, so terminal teardown deliberately waits to join. */
    if (QThread::currentThread() == this) {
        qFatal("PLEROMA RenderWorker cannot be destroyed from its own thread");
    }
    wait();
}

quint64 RenderWorker::latestEpoch() const noexcept
{
    return m_latestEpoch.load(std::memory_order_acquire);
}

bool RenderWorker::ownsEpoch(quint64 completed, quint64 latest) noexcept
{
    return completed != 0 && completed == latest;
}

bool RenderWorker::waitUntilIdle(std::chrono::milliseconds timeout)
{
    std::unique_lock<std::mutex> lock(m_mutex);
    return m_idle.wait_for(lock, timeout, [this]() {
        return !m_running && !m_pending.has_value();
    });
}

void RenderWorker::run()
{
    for (;;) {
        RenderRequest request;
        std::shared_ptr<CancellationFlag> cancellation;

        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_ready.wait(lock, [this]() {
                return m_stopping || m_pending.has_value();
            });
            if (m_stopping) break;

            request = std::move(*m_pending);
            m_pending.reset();
            cancellation = std::make_shared<CancellationFlag>(false);
            m_runningCancellation = cancellation;
            m_running = true;
        }

        RenderResult result;
        try {
            result = m_operation(request, *cancellation);
        } catch (const std::exception &exception) {
            result = terminalResult(request, RenderStatus::Failed,
                                    QString::fromUtf8(exception.what()));
        } catch (...) {
            result = terminalResult(request, RenderStatus::Failed,
                                    QStringLiteral("render operation failed unexpectedly"));
        }
        result.epoch = request.epoch;
        if (cancellation->load(std::memory_order_acquire)) {
            result.status = RenderStatus::Cancelled;
            result.image = {};
        }

        bool publish = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            publish = !m_stopping && result.status != RenderStatus::Cancelled &&
                      ownsEpoch(request.epoch,
                                m_latestEpoch.load(std::memory_order_acquire));
            if (m_runningCancellation == cancellation) {
                m_runningCancellation.reset();
                m_running = false;
            }
            if (!m_pending.has_value()) m_idle.notify_all();
        }

        if (publish) emit resultReady(std::move(result));
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    m_runningCancellation.reset();
    m_running = false;
    m_idle.notify_all();
}

} // namespace pleroma
