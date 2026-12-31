// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDiffModel.h"
#include "SuTextEncoding.h"

#include <QFile>
#include <QFileInfo>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief Reads one plain-text diff side.
 * @details Refuses files above the model cap and files whose first 8 KiB contain a NUL byte
 * (a binary file), and normalizes CRLF to LF. The error is display text.
 */
inline bool readSuDiffFile(const QString& path, QString* text, QString* error)
{
    const QFileInfo info { path };
    if (!info.isFile())
    {
        if (error)
        {
            *error = SuDiffModel::tr("The file does not exist: %1").arg(path);
        }
        return false;
    }
    if (info.size() > SuDiffModel::MaxBytesPerSide)
    {
        if (error)
        {
            *error = SuDiffModel::tr("The file is too large to compare: %1").arg(path);
        }
        return false;
    }

    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = SuDiffModel::tr("The file cannot be read: %1").arg(path);
        }
        return false;
    }
    const QByteArray bytes = file.readAll();
    const QString fallback = SuTextEncoding::defaultForPath(path);
    const QString bom = SuTextEncoding::bomEncoding(bytes);
    const bool wide = SuTextEncoding::isWideEncoding(bom.isEmpty() ? fallback : bom);
    if (bytes.left(8192).contains('\0') && !wide)
    {
        if (error)
        {
            *error = SuDiffModel::tr("Binary files cannot be compared: %1").arg(path);
        }
        return false;
    }

    QString value = SuTextEncoding::decode(bytes, fallback, false).text;
    value.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    if (text)
    {
        *text = value;
    }
    return true;
}

QT_END_NAMESPACE
