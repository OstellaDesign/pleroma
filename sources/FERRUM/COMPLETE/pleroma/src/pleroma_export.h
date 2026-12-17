/*
 * pleroma_export.h -- frame ownership and atomic PNG publication.
 */

#pragma once

#include <QImage>
#include <QString>
#include <QtGlobal>

namespace pleroma {

bool mayExportFrame(quint64 displayedEpoch,
                    quint64 requestedEpoch,
                    quint64 latestWorkerEpoch,
                    bool hasImage) noexcept;

bool exportPngAtomically(const QImage& image,
                         const QString& path,
                         QString* error = nullptr);

}  // namespace pleroma
