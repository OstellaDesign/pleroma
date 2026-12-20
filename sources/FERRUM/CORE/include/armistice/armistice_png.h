#pragma once

#include <QImage>
#include <QSaveFile>

namespace Armistice {
// Commit only a complete PNG. Direct writes would truncate an existing
// export if encoding or the final write failed.
inline bool savePngAtomic(const QImage& image, const QString& path, QString* error = nullptr) {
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
} // namespace Armistice
