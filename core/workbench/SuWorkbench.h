// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProductInfo.h"

#include <QcwWorkbench.h>

#include <QStringList>

QT_BEGIN_NAMESPACE

class QcwResourcePaths;
class SuWorkbenchPrivate;

/**
 * @class SuWorkbench
 * @brief The gusu application: a QcwWorkbench that creates SuMainWindow instances.
 *
 * @details Before any window is restored, preStart() resolves the one workspace of this
 * process, acquires its lock and loads its projects. A workspace requested on the command
 * line wins over the last used one; otherwise the user picks one from a dialog. A second
 * process on the same workspace is refused with the owner reported by the lock.
 */
class GUSU_EXPORT SuWorkbench : public QcwWorkbench
{
    Q_OBJECT
public:
    explicit SuWorkbench(const SuProductInfo& product,
                         const QLatin1String& mainWindowType,
                         const QStringList& pluginBuckets);
    ~SuWorkbench() override;

    QLatin1String mainWindowType() const;

    /// The workspace named by --workspace; empty means "last used or ask".
    void setRequestedWorkspace(const QString& workspaceName);

    /// The process exit code the caller should return when start() fails.
    int exitCode() const;

protected:
    bool processCommandLineArguments() override;
    bool setConfigDirectory() override;
    void configureResourcePaths(QcwResourcePaths& paths) override;
    void retranslateGlobalActions() override;

    QcwWindow* createWindow() override;
    bool preStart() override;
    bool postStart() override;

private:
    SuWorkbenchPrivate* impl;
};

QT_END_NAMESPACE
