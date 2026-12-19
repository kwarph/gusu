// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The C/C++ tree-sitter language data.
 *
 * @details Grammar, the curated highlights query (a plugin resource), the capture overrides and
 * the 128 KiB measured cap. The query is loaded lazily on first use, so a deployment without the
 * resource still parses (the highlighter then reports unavailable and the editor falls back to
 * the lexical SuCppHighlighter).
 */
GUSU_EXPORT const SuTreeSitterLanguage& suCppTreeSitterLanguage();

/**
 * @brief Neutralizes Qt/C++ macros the tree-sitter grammar cannot parse.
 *
 * @details Replaces structural macros such as GUSU_EXPORT, Q_OBJECT, QT_BEGIN_NAMESPACE and
 * signals:/slots: with same-length C++ placeholders in the UTF-8 parse mirror. The document
 * text is untouched. Every rewritten token is returned as a byte range so the highlighter can
 * paint the original text as a macro.
 */
GUSU_EXPORT QVector<QPair<quint32, quint32>> suCppSourceNormalizer(QByteArray& source);

QT_END_NAMESPACE
