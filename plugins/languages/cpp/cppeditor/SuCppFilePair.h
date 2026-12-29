// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppFilePair
 * @brief Finds the C/C++ header/source counterpart of a file (Ctrl+Tab).
 *
 * @details The counterpart is searched in the file's directory and in nearby
 * <tt>include/</tt>/<tt>src/</tt> directories up to two levels above it. The first existing
 * candidate in the extension preference order wins; no new files are created.
 */
class SuCppFilePair
{
public:
    /**
     * @brief The existing counterpart of @p filePath, or an empty string.
     * @details The result is absolute and clean but not canonicalized, so it keeps the
     * caller's path (including a symlinked project prefix) and matches SuEditor::filePath().
     */
    static QString counterpart(const QString& filePath);
};

QT_END_NAMESPACE
