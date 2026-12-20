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
    : QObject(parent)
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
}

RenderWorker::~RenderWorker()
{
    shutdown();
}

quint64 RenderWorker::submit(RenderRequest request)
{
    return m_jobs.submitPreview([this, request = std::move(request)](const auto& token) mutable {
        request.epoch = token.generation;
        RenderResult result;
        try {
            result = m_operation(request, *token.stop);
        } catch (const std::exception &exception) {
            result = terminalResult(request, RenderStatus::Failed,
                                    QString::fromUtf8(exception.what()));
        } catch (...) {
            result = terminalResult(request, RenderStatus::Failed,
                                    QStringLiteral("render operation failed unexpectedly"));
        }
        result.epoch = request.epoch;
        if (!token.cancelled() && result.status != RenderStatus::Cancelled
            && ownsEpoch(request.epoch, latestEpoch())) emit resultReady(std::move(result));
    });
}

quint64 RenderWorker::invalidate() { return m_jobs.invalidatePreview(); }
void RenderWorker::shutdown() { m_jobs.drain(); }
quint64 RenderWorker::latestEpoch() const noexcept { return m_jobs.latestPreview(); }

bool RenderWorker::ownsEpoch(quint64 completed, quint64 latest) noexcept
{
    return completed != 0 && completed == latest;
}

bool RenderWorker::waitUntilIdle(std::chrono::milliseconds timeout)
{
    return m_jobs.waitUntilIdle(timeout);
}

} // namespace pleroma
