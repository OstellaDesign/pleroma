#pragma once

#include "armistice_paths.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace Armistice {
// Values are scoped to the current app and runtime profile. An unavailable
// state root must never silently write settings to the working directory.
class UiState {
public:
    explicit UiState(const QString& appId) {
        const auto dir = Paths::appStateDirectory(appId);
        if (!dir.isEmpty() && QDir::isAbsolutePath(dir))
            m_file = QDir(dir).filePath(QStringLiteral("ui.ini"));
    }

    QVariant value(const QString& key, const QVariant& fallback = {}) const {
        if (m_file.isEmpty() || !QFileInfo::exists(m_file)) return fallback;
        return QSettings(m_file, QSettings::IniFormat).value(key, fallback);
    }

    bool setValue(const QString& key, const QVariant& value) const {
        if (m_file.isEmpty() || !QDir().mkpath(QFileInfo(m_file).absolutePath())) return false;
        QSettings settings(m_file, QSettings::IniFormat);
        settings.setValue(key, value);
        settings.sync();
        return settings.status() == QSettings::NoError;
    }

    QString exportFolder(const QString& fallback) const {
        const QString saved = value(QStringLiteral("export/pngFolder")).toString();
        const QFileInfo info(saved);
        return !saved.isEmpty() && info.isAbsolute() && info.isDir() && info.isWritable()
            ? saved : fallback;
    }

    // Only called on successful publication. Keep the directory alone.
    bool rememberExport(const QString& path) const {
        const QFileInfo file(path);
        return file.isFile() && setValue(QStringLiteral("export/pngFolder"), file.absolutePath());
    }

private:
    QString m_file;
};
} // namespace Armistice
