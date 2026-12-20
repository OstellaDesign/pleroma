/* pleroma_export.cpp -- see pleroma_export.h. */

#include "armistice/armistice_png.h"
#include "pleroma_export.h"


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
    return Armistice::savePngAtomic(image, path, error);
}

}  // namespace pleroma
