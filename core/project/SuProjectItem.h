// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProjectModelTypes.h"

#include <QcwTreeItem.h>

#include <QString>

QT_BEGIN_NAMESPACE

struct GUSU_EXPORT SuProjectItem : public QcwTreeItem
{
    explicit SuProjectItem(QcwTreeItem* parent = nullptr);
    QString fullPath() const;

    /// A top-level row: the row of a project itself, not a directory inside one.
    bool isProjectNode() const
    {
        return path.isEmpty();
    }

    QString project;
    QString name;
    QString path; // Path relative to the root directory of the project
    SuVcsStatus status { SuVcsStatus::Untouched };
    bool isFile { true };
    bool isVirtualNode { false };
    bool isProjectClosed { false };
    bool childrenLoaded { false };
};

QT_END_NAMESPACE
