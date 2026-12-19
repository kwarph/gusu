// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectBuildFileSync.h"

#include <QObject>
#include <QStringList>

QT_BEGIN_NAMESPACE

class SuMesonFileModel;

/// Keeps literal sources of the nearest meson.build in sync with ProjectView operations.
class SuMesonProjectSync : public QObject, public SuProjectBuildFileSync
{
    Q_OBJECT
public:
    explicit SuMesonProjectSync(QObject* parent = nullptr);

    bool isAvailableFor(const QString& path) const override;
    bool isManaging(const QString& path) const override;
    bool setManaging(const QString& path, bool enabled) override;
    QString actionText(const QString& path = {}) const override;
    QString fileDialogFilter(const QString& path = {}) const override;
    SuProjectBuildFileSyncResult addExistingFiles(const QStringList& files) override;

    void pathsCreated(const QStringList& paths) override;
    void pathsMoved(const QString& oldPath, const QString& newPath) override;
    void pathsRemoved(const QStringList& paths) override;

private:
    struct Batch
    {
        QStringList added;
        QStringList skipped;
        QStringList messages;
        QStringList failures;
    };

    void addFile(const QString& file, Batch* batch);
    void removeFile(const QString& file, Batch* batch);
    void moveFile(const QString& oldPath, const QString& newPath, Batch* batch);
    bool apply(const QString& buildFile, const QString& before, const QString& after, Batch* batch);
    QString buildFileFor(const QString& path) const;
    QString currentText(const QString& buildFile, bool* ok = nullptr) const;
    QString relativeToBuildFile(const QString& buildFile, const QString& path) const;
    bool managedFor(const QString& path) const;
};

QT_END_NAMESPACE
