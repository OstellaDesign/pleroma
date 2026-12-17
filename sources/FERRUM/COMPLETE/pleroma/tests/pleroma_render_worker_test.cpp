#include "pleroma_engine.h"
#include "pleroma_export.h"
#include "pleroma_palette.h"
#include "pleroma_preset_store.h"
#include "pleroma_render_worker.h"
#include "pleroma_types.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonObject>
#include <QObject>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace pleroma {
struct EscapeFieldCacheProbe {
    static quint64 computations(const EscapeFieldCache &cache) { return cache.m_computations; }
    static quint64 hits(const EscapeFieldCache &cache) { return cache.m_hits; }
    static size_t pixels(const EscapeFieldCache &cache) { return cache.m_escape.size(); }
};
}

namespace {

using namespace std::chrono_literals;

class TestContext final {
public:
    void check(bool condition, const char *message)
    {
        if (condition) return;
        ++m_failures;
        qCritical().noquote() << "FAIL:" << message;
    }

    int failures() const noexcept { return m_failures; }

private:
    int m_failures = 0;
};

pleroma::RenderRequest tinyRequest()
{
    pleroma::RenderRequest request;
    request.type = pleroma::FractalType::MANDELBROT;
    request.xMin = -2.5;
    request.xMax = 1.0;
    request.yMin = -1.25;
    request.yMax = 1.25;
    request.width = 16;
    request.height = 12;
    request.maxIter = 48;
    request.aaLevel = 1;
    request.background = QColor(3, 4, 5);
    return request;
}

void testEscapeFieldReuse(TestContext &context)
{
    using namespace pleroma;
    using Probe = EscapeFieldCacheProbe;
    std::atomic_bool cancellation{false};
    for (int type = 0; type < static_cast<int>(FractalType::NUM_FRACTALS); ++type) {
        EscapeFieldCache cache;
        auto request = tinyRequest();
        request.type = static_cast<FractalType>(type);
        request.p1 = 0.2; request.p2 = -0.1;
        const auto first = cache.render(request, cancellation);
        context.check(first.status == RenderStatus::Success, "initial cached render failed");
        request.hueShift = 0.37; request.epoch = 5;
        request.background = QColor(7, 8, 9);
        const auto recolored = cache.render(request, cancellation);
        const auto baseline = renderRequest(request, cancellation);
        context.check(recolored.status == RenderStatus::Success && recolored.epoch == 5 &&
                      recolored.image == baseline.image,
                      "cached hue/background remap changed pixels or epoch");
        context.check(Probe::computations(cache) == 1 && Probe::hits(cache) == 1,
                      "color-only request recomputed the escape field");
    }

    using Mutation = std::function<void(RenderRequest&)>;
    const std::vector<Mutation> mutations = {
        [](auto &r) { r.type = FractalType::JULIA; },
        [](auto &r) { r.xMin += 0.1; }, [](auto &r) { r.xMax += 0.1; },
        [](auto &r) { r.yMin += 0.1; }, [](auto &r) { r.yMax += 0.1; },
        [](auto &r) { ++r.width; }, [](auto &r) { ++r.height; },
        [](auto &r) { ++r.maxIter; }, [](auto &r) { ++r.aaLevel; },
        [](auto &r) { r.p1 += 0.1; }, [](auto &r) { r.p2 += 0.1; },
        [](auto &r) { r.p1 = -0.0; }, [](auto &r) { r.p2 = -0.0; }
    };
    for (const auto &mutate : mutations) {
        EscapeFieldCache cache;
        auto request = tinyRequest();
        cache.render(request, cancellation);
        mutate(request);
        const auto changed = cache.render(request, cancellation);
        context.check(changed.status == RenderStatus::Success &&
                      changed.image == renderRequest(request, cancellation).image &&
                      Probe::computations(cache) == 2 && Probe::hits(cache) == 0,
                      "a compute-key mutation reused an incompatible field");
    }

    EscapeFieldCache cache;
    auto request = tinyRequest();
    cache.render(request, cancellation);
    cancellation.store(true);
    context.check(cache.render(request, cancellation).status == RenderStatus::Cancelled,
                  "cancelled cache hit published pixels");
    auto changed = request; changed.width++;
    context.check(cache.render(changed, cancellation).status == RenderStatus::Cancelled,
                  "cancelled cache miss published pixels");
    cancellation.store(false);
    auto invalid = request; invalid.hueShift = std::numeric_limits<double>::quiet_NaN();
    context.check(cache.render(invalid, cancellation).status == RenderStatus::InvalidRequest,
                  "cache hit bypassed color-parameter validation");
    context.check(cache.render(request, cancellation).status == RenderStatus::Success &&
                  Probe::computations(cache) == 1 && Probe::hits(cache) == 1,
                  "cancelled or invalid request poisoned the previous complete field");

    EscapeFieldCache bounded(100); // This 192px fixture is valid but not retained.
    bounded.render(request, cancellation);
    bounded.render(request, cancellation);
    context.check(Probe::computations(bounded) == 2 && Probe::pixels(bounded) == 0,
                  "cache retained a field beyond its explicit memory budget");
}

pleroma::RenderResult syntheticSuccess(const pleroma::RenderRequest &request)
{
    pleroma::RenderResult result;
    result.epoch = request.epoch;
    result.status = pleroma::RenderStatus::Success;
    result.image = QImage(request.width, request.height, QImage::Format_ARGB32);
    result.image.fill(qRgb(12, 34, 56));
    return result;
}

bool pumpUntil(const std::function<bool()> &predicate,
               std::chrono::milliseconds timeout)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeout.count()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        std::this_thread::sleep_for(1ms);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return predicate();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(bytes) == bytes.size() && file.flush();
}

void testPromptSubmissionAndHeartbeat(TestContext &context,
                                      QCoreApplication &application)
{
    QObject receiver;
    int heartbeats = 0;
    int publications = 0;
    QThread *publicationThread = nullptr;

    QTimer heartbeat;
    heartbeat.setInterval(5);
    QObject::connect(&heartbeat, &QTimer::timeout, &receiver, [&heartbeats]() {
        ++heartbeats;
    });
    heartbeat.start();

    pleroma::RenderWorker worker(
        [](const pleroma::RenderRequest &request,
           const pleroma::RenderWorker::CancellationFlag &cancellation) {
            for (int elapsed = 0; elapsed < 160; elapsed += 2) {
                if (cancellation.load(std::memory_order_acquire)) {
                    pleroma::RenderResult cancelled;
                    cancelled.epoch = request.epoch;
                    cancelled.status = pleroma::RenderStatus::Cancelled;
                    return cancelled;
                }
                std::this_thread::sleep_for(2ms);
            }
            return pleroma::renderRequest(request, cancellation);
        });

    QObject::connect(&worker, &pleroma::RenderWorker::resultReady,
                     &receiver,
                     [&publications, &publicationThread](pleroma::RenderResult) {
                         ++publications;
                         publicationThread = QThread::currentThread();
                     },
                     Qt::QueuedConnection);

    QElapsedTimer submitTimer;
    submitTimer.start();
    const quint64 epoch = worker.submit(tinyRequest());
    const qint64 submitMilliseconds = submitTimer.elapsed();

    context.check(epoch != 0, "submit must assign an epoch");
    context.check(submitMilliseconds < 100,
                  "submit must return promptly instead of rendering inline");
    context.check(pumpUntil([&publications]() { return publications == 1; }, 3s),
                  "queued render result did not arrive");
    context.check(heartbeats >= 5,
                  "main event-loop heartbeat stalled while rendering");
    context.check(publicationThread == application.thread(),
                  "result publication must execute on the GUI/main thread");
    context.check(worker.waitUntilIdle(1s), "worker did not become idle");
    heartbeat.stop();
    worker.shutdown();
}

void testLatestOnlyCoalescing(TestContext &context)
{
    QObject receiver;
    std::mutex mutex;
    std::condition_variable condition;
    bool firstStarted = false;
    bool releaseFirst = false;
    std::vector<quint64> executed;
    std::vector<quint64> published;

    pleroma::RenderWorker worker(
        [&mutex, &condition, &firstStarted, &releaseFirst, &executed](
            const pleroma::RenderRequest &request,
            const pleroma::RenderWorker::CancellationFlag&) {
            std::unique_lock<std::mutex> lock(mutex);
            executed.push_back(request.epoch);
            if (executed.size() == 1U) {
                firstStarted = true;
                condition.notify_all();
                condition.wait(lock, [&releaseFirst]() { return releaseFirst; });
            }
            lock.unlock();
            return syntheticSuccess(request);
        });

    QObject::connect(&worker, &pleroma::RenderWorker::resultReady,
                     &receiver,
                     [&published](pleroma::RenderResult result) {
                         published.push_back(result.epoch);
                     },
                     Qt::QueuedConnection);

    const quint64 first = worker.submit(tinyRequest());
    {
        std::unique_lock<std::mutex> lock(mutex);
        context.check(condition.wait_for(lock, 2s, [&firstStarted]() {
                          return firstStarted;
                      }),
                      "first coalescing request did not start");
    }

    const quint64 second = worker.submit(tinyRequest());
    const quint64 third = worker.submit(tinyRequest());
    {
        std::lock_guard<std::mutex> lock(mutex);
        releaseFirst = true;
    }
    condition.notify_all();

    context.check(first != 0 && first < second && second < third,
                  "request epochs must be nonzero and monotonic");
    context.check(pumpUntil([&published]() { return published.size() == 1U; }, 3s),
                  "latest coalesced render was not published");
    context.check(worker.waitUntilIdle(1s), "coalescing worker did not become idle");

    std::vector<quint64> executedCopy;
    {
        std::lock_guard<std::mutex> lock(mutex);
        executedCopy = executed;
    }
    context.check(executedCopy.size() == 2U &&
                  executedCopy.front() == first && executedCopy.back() == third,
                  "single-flight queue must skip the superseded middle request");
    context.check(published.size() == 1U && published.front() == third,
                  "only the newest owned epoch may publish");
    context.check(worker.latestEpoch() == third,
                  "latest epoch observation disagrees with submitted work");
    context.check(!pleroma::RenderWorker::ownsEpoch(first, third) &&
                  pleroma::RenderWorker::ownsEpoch(third, third),
                  "stale-result ownership gate is incorrect");
    worker.shutdown();
}

void testCancellationAndTerminalJoin(TestContext &context)
{
    QObject receiver;
    std::mutex mutex;
    std::condition_variable condition;
    bool operationStarted = false;
    int publications = 0;
    pleroma::EscapeFieldCache cache;

    pleroma::RenderWorker worker(
        [&mutex, &condition, &operationStarted, &cache](
            const pleroma::RenderRequest &request,
            const pleroma::RenderWorker::CancellationFlag &cancellation) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                operationStarted = true;
            }
            condition.notify_all();
            return cache.render(request, cancellation);
        });

    QObject::connect(&worker, &pleroma::RenderWorker::resultReady,
                     &receiver,
                     [&publications](pleroma::RenderResult) {
                         ++publications;
                     },
                     Qt::QueuedConnection);

    pleroma::RenderRequest request = tinyRequest();
    request.xMin = -1.0e-6;
    request.xMax = 1.0e-6;
    request.yMin = -1.0e-6;
    request.yMax = 1.0e-6;
    request.width = 512;
    request.height = 512;
    request.maxIter = 1000000;

    context.check(worker.submit(request) != 0,
                  "cancellation request was not accepted");
    {
        std::unique_lock<std::mutex> lock(mutex);
        context.check(condition.wait_for(lock, 2s, [&operationStarted]() {
                          return operationStarted;
                      }),
                      "production render operation did not start");
    }
    std::this_thread::sleep_for(40ms);

    QElapsedTimer shutdownTimer;
    shutdownTimer.start();
    worker.shutdown();
    const qint64 shutdownMilliseconds = shutdownTimer.elapsed();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

    context.check(shutdownMilliseconds < 5000,
                  "cooperative cancellation did not unblock terminal join promptly");
    context.check(!worker.isRunning(),
                  "shutdown returned before the owned thread terminated");
    context.check(publications == 0,
                  "cancelled/closing render must not publish a result");
    context.check(pleroma::EscapeFieldCacheProbe::pixels(cache) == 0,
                  "cancelled computation retained a partial escape field");
}

void testEveryFractalAndDimensions(TestContext &context)
{
    std::atomic_bool cancellation{false};
    for (int index = 0;
         index < static_cast<int>(pleroma::FractalType::NUM_FRACTALS);
         ++index) {
        const auto type = static_cast<pleroma::FractalType>(index);
        const pleroma::FractalPreset &preset = pleroma::preset(type);
        pleroma::RenderRequest request;
        request.epoch = static_cast<quint64>(index + 1);
        request.type = type;
        request.xMin = preset.xMin;
        request.xMax = preset.xMax;
        request.yMin = preset.yMin;
        request.yMax = preset.yMax;
        request.width = 24;
        request.height = 18;
        request.maxIter = std::min(preset.maxIter, 64);
        request.p1 = preset.p1;
        request.p2 = preset.p2;
        request.hueShift = preset.hueShift;
        request.background = QColor(3, 4, 5);

        const pleroma::RenderResult result =
            pleroma::renderRequest(request, cancellation);
        context.check(result.status == pleroma::RenderStatus::Success,
                      "a canonical fractal preset failed its production render path");
        context.check(result.image.width() == request.width &&
                      result.image.height() == request.height,
                      "production output dimensions do not match the request snapshot");
        context.check(result.image.format() == QImage::Format_ARGB32,
                      "production output format changed from ARGB32");
    }
}

void testPipelineParity(TestContext &context)
{
    std::atomic_bool cancellation{false};
    pleroma::RenderRequest request = tinyRequest();
    request.epoch = 77;
    request.width = 31;
    request.height = 23;
    request.maxIter = 96;
    request.hueShift = 0.37;

    const pleroma::RenderResult workerPath =
        pleroma::renderRequest(request, cancellation);
    const std::vector<double> escape = pleroma::computeFractal(
        request.type, request.xMin, request.xMax, request.yMin, request.yMax,
        request.width, request.height, request.maxIter, request.p1, request.p2,
        request.aaLevel, &cancellation);
    const std::vector<float> lut = pleroma::buildColormap(
        256, request.hueShift, request.background);
    const QImage directPath = pleroma::applyColormap(
        escape, request.width, request.height, lut, request.maxIter,
        &cancellation);

    context.check(workerPath.status == pleroma::RenderStatus::Success,
                  "worker production pipeline failed parity fixture");
    context.check(!directPath.isNull() && workerPath.image == directPath,
                  "asynchronous snapshot path changed valid fractal pixels");
}

void testExtremeGeometryFailsClosed(TestContext &context)
{
    std::atomic_bool cancellation{false};
    const auto expectInvalid = [&context, &cancellation](
        const pleroma::RenderRequest &request, const char *message) {
        const pleroma::RenderResult result =
            pleroma::renderRequest(request, cancellation);
        context.check(result.status == pleroma::RenderStatus::InvalidRequest &&
                      result.image.isNull(), message);
    };

    pleroma::RenderRequest request = tinyRequest();
    request.width = std::numeric_limits<int>::max();
    expectInvalid(request, "INT_MAX width must fail before allocation");

    request = tinyRequest();
    request.width = 16384;
    request.height = 16384;
    expectInvalid(request, "oversized pixel product must fail before allocation");

    request = tinyRequest();
    request.xMin = std::numeric_limits<double>::quiet_NaN();
    expectInvalid(request, "NaN viewport must fail closed");

    request = tinyRequest();
    request.xMin = -std::numeric_limits<double>::max();
    request.xMax = std::numeric_limits<double>::max();
    expectInvalid(request, "overflowing viewport span must fail closed");

    request = tinyRequest();
    request.xMin = 0.0;
    request.xMax = std::numeric_limits<double>::max();
    expectInvalid(request, "finite viewport mapping overflow must fail closed");

    request = tinyRequest();
    request.xMax = request.xMin;
    expectInvalid(request, "degenerate viewport must fail closed");

    request = tinyRequest();
    request.p1 = std::numeric_limits<double>::infinity();
    expectInvalid(request, "nonfinite fractal parameters must fail closed");

    request = tinyRequest();
    request.hueShift = std::numeric_limits<double>::infinity();
    expectInvalid(request, "nonfinite hue must fail closed");

    request = tinyRequest();
    request.maxIter = 0;
    expectInvalid(request, "zero iterations must fail closed");

    request = tinyRequest();
    request.maxIter = 1000001;
    expectInvalid(request, "excessive iterations must fail closed");

    request = tinyRequest();
    request.aaLevel = 17;
    expectInvalid(request, "excessive antialiasing must fail closed");

    request = tinyRequest();
    request.type = static_cast<pleroma::FractalType>(255);
    expectInvalid(request, "unknown fractal enum must fail closed");

    request = tinyRequest();
    request.background = QColor();
    expectInvalid(request, "invalid background color must fail closed");

    const std::vector<float> lut =
        pleroma::buildColormap(256, 0.0, QColor(1, 2, 3));
    const std::vector<double> hostileEscape{
        -std::numeric_limits<double>::max()
    };
    const QImage hostileImage =
        pleroma::applyColormap(hostileEscape, 1, 1, lut, 64);
    context.check(!hostileImage.isNull(),
                  "hostile finite escape value must be clamped without integer overflow");
}

void testExportEpochOwnership(TestContext &context)
{
    constexpr quint64 displayedA = 41;
    constexpr quint64 requestedB = 42;

    context.check(pleroma::mayExportFrame(
                      displayedA, displayedA, displayedA, true),
                  "the currently displayed A frame must be exportable");
    context.check(!pleroma::mayExportFrame(
                      displayedA, requestedB, requestedB, true),
                  "A must be rejected immediately after B is requested");
    context.check(!pleroma::mayExportFrame(
                      displayedA, requestedB, displayedA, true),
                  "disagreement between request and worker ownership must reject export");
    context.check(pleroma::mayExportFrame(
                      requestedB, requestedB, requestedB, true),
                  "B must become exportable only after B is displayed and current");
    context.check(!pleroma::mayExportFrame(0, 0, 0, true),
                  "epoch zero must never own an exportable frame");
    context.check(!pleroma::mayExportFrame(
                      requestedB, requestedB, requestedB, false),
                  "an owned epoch without an image must not export");
}

void testAtomicPngExport(TestContext &context)
{
    QTemporaryDir temporary;
    context.check(temporary.isValid(),
                  "temporary export directory could not be created");
    if (!temporary.isValid()) return;

    QImage source(7, 5, QImage::Format_ARGB32);
    for (int row = 0; row < source.height(); ++row) {
        for (int column = 0; column < source.width(); ++column) {
            source.setPixel(column, row,
                            qRgba(column * 31, row * 43,
                                  (column + row) * 19, 255));
        }
    }

    const QByteArray sentinel("PLEROMA_SENTINEL_DO_NOT_REPLACE");
    const QString validPath = temporary.filePath(QStringLiteral("valid.png"));
    context.check(writeFile(validPath, sentinel),
                  "valid-export sentinel fixture could not be written");
    QString error = QStringLiteral("stale error");
    context.check(pleroma::exportPngAtomically(source, validPath, &error),
                  "valid PNG did not commit atomically");
    context.check(error.isEmpty(),
                  "successful atomic export must clear the output error");
    const QImage restored(validPath);
    context.check(!restored.isNull() && restored.size() == source.size() &&
                  restored.convertToFormat(QImage::Format_ARGB32) == source,
                  "committed PNG does not preserve the source pixels");

    const QString nullPath = temporary.filePath(QStringLiteral("null.png"));
    context.check(writeFile(nullPath, sentinel),
                  "null-export sentinel fixture could not be written");
    error.clear();
    context.check(!pleroma::exportPngAtomically(QImage(), nullPath, &error),
                  "null image must be rejected before publication");
    context.check(!error.isEmpty(),
                  "null-image rejection must explain the failure");
    context.check(readFile(nullPath) == sentinel,
                  "null-image failure clobbered the existing destination");

#ifdef _WIN32
    const QString lockedPath =
        temporary.filePath(QStringLiteral("locked_commit.png"));
    context.check(writeFile(lockedPath, sentinel),
                  "locked-export sentinel fixture could not be written");
    const std::wstring nativePath =
        QDir::toNativeSeparators(lockedPath).toStdWString();
    const HANDLE lockedFile = CreateFileW(
        nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    context.check(lockedFile != INVALID_HANDLE_VALUE,
                  "Windows sharing-lock fixture could not be acquired");
    if (lockedFile != INVALID_HANDLE_VALUE) {
        error.clear();
        context.check(!pleroma::exportPngAtomically(source, lockedPath, &error),
                      "destination sharing lock must force atomic commit failure");
        context.check(!error.isEmpty(),
                      "commit failure must report an error");
        context.check(CloseHandle(lockedFile) != FALSE,
                      "Windows sharing-lock fixture did not close cleanly");
        context.check(readFile(lockedPath) == sentinel,
                      "failed atomic commit replaced the locked sentinel");
    }
#endif
}

void testPresetCollisionPublication(TestContext &context)
{
    const QDateTime firstMillisecond = QDateTime::fromString(
        QStringLiteral("2026-07-16T12:34:56.001Z"), Qt::ISODateWithMs);
    const QDateTime secondMillisecond = firstMillisecond.addMSecs(1);
    const QString firstToken =
        pleroma::presetTimestampToken(firstMillisecond);
    const QString secondToken =
        pleroma::presetTimestampToken(secondMillisecond);
    context.check(firstToken.endsWith(QStringLiteral("_001")) &&
                  secondToken.endsWith(QStringLiteral("_002")) &&
                  firstToken != secondToken,
                  "preset timestamp token must retain millisecond identity");

    QTemporaryDir temporary;
    context.check(temporary.isValid(),
                  "temporary preset directory could not be created");
    if (!temporary.isValid()) return;

    const QString desired = temporary.filePath(
        QStringLiteral("PRESET_MANDELBROT_20260716_123456_001.json"));
    QJsonObject firstObject;
    firstObject.insert(QStringLiteral("serial"), 1);
    QJsonObject secondObject;
    secondObject.insert(QStringLiteral("serial"), 2);

    const pleroma::PresetSaveResult first = pleroma::savePresetDocument(
        QJsonDocument(firstObject), desired);
    const QByteArray firstBytes = readFile(first.path);
    const pleroma::PresetSaveResult second = pleroma::savePresetDocument(
        QJsonDocument(secondObject), desired);

    context.check(first.succeeded && second.succeeded,
                  "two same-name preset saves must both publish safely");
    context.check(first.path != second.path &&
                  QFileInfo(first.path).fileName() == QFileInfo(desired).fileName() &&
                  QFileInfo(second.path).completeBaseName().endsWith(
                      QStringLiteral("_COLLISION")),
                  "second same-name preset must receive a deterministic collision suffix");
    context.check(readFile(first.path) == firstBytes,
                  "second preset save replaced the first preset leaf");

    const QJsonDocument firstDocument =
        QJsonDocument::fromJson(readFile(first.path));
    const QJsonDocument secondDocument =
        QJsonDocument::fromJson(readFile(second.path));
    context.check(firstDocument.object().value(QStringLiteral("serial")).toInt() == 1 &&
                  secondDocument.object().value(QStringLiteral("serial")).toInt() == 2,
                  "collision-safe preset leaves do not contain their originating documents");
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    TestContext context;

    testPromptSubmissionAndHeartbeat(context, application);
    testLatestOnlyCoalescing(context);
    testCancellationAndTerminalJoin(context);
    testEveryFractalAndDimensions(context);
    testPipelineParity(context);
    testEscapeFieldReuse(context);
    testExtremeGeometryFailsClosed(context);
    testExportEpochOwnership(context);
    testAtomicPngExport(context);
    testPresetCollisionPublication(context);

    if (context.failures() == 0) {
        qInfo().noquote() << "PLEROMA render worker contract: PASS";
        return 0;
    }
    qCritical().noquote() << "PLEROMA render worker contract failures:"
                          << context.failures();
    return 1;
}
