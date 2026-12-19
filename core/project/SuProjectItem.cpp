// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectItem.h"
#include "QcwTreeItem.h"
#include "SuProjectManager.h"
#include "SuProject.h"

#include <QFileInfo>
#include <QDir>

QT_BEGIN_NAMESPACE

SuProjectItem::SuProjectItem(QcwTreeItem* parent) :
    QcwTreeItem { parent }
{
}

QString SuProjectItem::fullPath() const
{
    if (isVirtualNode)
    {
        return {};
    }

    auto prj = projectManager->getByName(project);
    if (!prj)
    {
        return {};
    }

    QFileInfo fi { QDir(prj->location()).filePath(path) };
    return fi.exists() ? QDir::cleanPath(fi.absoluteFilePath()) : QString {};
}

QT_END_NAMESPACE
