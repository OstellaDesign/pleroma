/*
 * pleroma_preset_store.h -- collision-safe preset naming and publication.
 */

#pragma once

#include <QDateTime>
#include <QJsonDocument>
#include <QString>

namespace pleroma {

struct PresetSaveResult {
    bool succeeded = false;
    QString path;
    QString error;
};

QString presetTimestampToken(const QDateTime &timestamp);

/* Reserves a deterministic collision suffix and publishes through CORE's
   durable no-replace transaction. Existing preset leaves are never replaced. */
PresetSaveResult savePresetDocument(const QJsonDocument &document,
                                    const QString &desiredPath);

} // namespace pleroma

