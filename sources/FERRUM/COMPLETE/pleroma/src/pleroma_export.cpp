/* pleroma_export.cpp -- see pleroma_export.h. */

#include "pleroma_export.h"

#include <QSaveFile>

namespace pleroma {

bool mayExportFrame(quint64 displayedEpoch,
                    quint64 requestedEpoch,
                    quint64 latestWorkerEpoch,
                    bool hasImage) noexcept {
    return hasImage && displayedEpoch != 0
        && displayedEpoch == requestedEpoch
        && displayedEpoch == latestWorkerEpoch;
}

bool exportPngAtomically(const QImage& image,
                         const QString& path,
                         QString* error) {
    if (error) error->clear();
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (image.isNull()) return fail(QStringLiteral("render image is empty"));
    if (path.isEmpty()) return fail(QStringLiteral("output path is empty"));

    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return fail(file.errorString());
    if (!image.save(&file, "PNG")) {
        file.cancelWriting();
        return fail(QStringLiteral("PNG encoder rejected the image"));
    }
    if (!file.commit()) return fail(file.errorString());
    return true;
}

}  // namespace pleroma
