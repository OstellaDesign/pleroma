#include "pleroma_preset_store.h"

#include "armistice/armistice_output_plan.h"

#include <QFileInfo>

namespace pleroma {

QString presetTimestampToken(const QDateTime &timestamp)
{
    if (!timestamp.isValid()) return {};
    return timestamp.toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
}

PresetSaveResult savePresetDocument(const QJsonDocument &document,
                                    const QString &desiredPath)
{
    PresetSaveResult result;
    if (document.isNull()) {
        result.error = QStringLiteral("preset document is empty");
        return result;
    }
    if (QFileInfo(desiredPath).suffix().compare(
            QStringLiteral("json"), Qt::CaseInsensitive) != 0) {
        result.error = QStringLiteral("preset destination must be a JSON file");
        return result;
    }

    Armistice::OutputPlan plan;
    result.path = plan.reserve(desiredPath, QStringLiteral("COLLISION"),
                               &result.error);
    if (result.path.isEmpty()) return result;

    Armistice::NewFileTransaction transaction(result.path);
    if (!transaction.open(&result.error)) return result;
    QFile *const stage = transaction.device();
    if (stage == nullptr) {
        result.error = QStringLiteral("preset staging device is unavailable");
        return result;
    }

    const QByteArray bytes = document.toJson(QJsonDocument::Indented);
    if (bytes.isEmpty() || stage->write(bytes) != bytes.size()) {
        result.error = stage->errorString().isEmpty()
            ? QStringLiteral("preset staging write was incomplete")
            : stage->errorString();
        return result;
    }
    if (!transaction.commit(&result.error)) return result;

    result.succeeded = true;
    return result;
}

} // namespace pleroma

