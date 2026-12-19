// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"

#include <QList>
#include <QtGlobal>

QT_BEGIN_NAMESPACE

/**
 * @struct SuTextHighlightSpan
 * @brief One syntax-coloured UTF-16 range in a text snapshot.
 *
 * @details The span is expressed in the coordinates of the snapshot text, not of a widget or
 * display row, so a producer (an editor's highlighter) and a consumer (the diff view) can agree
 * without sharing a document. @c role decides the color through SuEditorTheme; the consumer
 * owns the theme and can re-color the same spans after a palette change.
 */
struct SuTextHighlightSpan
{
    int start { 0 };
    int length { 0 };
    SuHighlightRole role { SuHighlightRole::Normal };
};

using SuTextHighlightSpans = QList<SuTextHighlightSpan>;

QT_END_NAMESPACE
