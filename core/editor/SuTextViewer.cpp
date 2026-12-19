// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTextViewer.h"

#include "SuFoldingController.h"

QT_BEGIN_NAMESPACE

SuTextViewer::SuTextViewer(QWidget* parent) :
    QWidget { parent }
{
}

SuTextViewer::~SuTextViewer() = default;

void SuTextViewer::setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks)
{
    Q_UNUSED(owner)
    Q_UNUSED(marks)
}

QList<SuGutterMark> SuTextViewer::gutterMarks(const QString& owner) const
{
    Q_UNUSED(owner)
    return {};
}

void SuTextViewer::clearGutterMarks(const QString& owner)
{
    Q_UNUSED(owner)
}

void SuTextViewer::setDiagnosticsColumnVisible(bool visible)
{
    Q_UNUSED(visible)
}

bool SuTextViewer::diagnosticsColumnVisible() const
{
    return false;
}

void SuTextViewer::addToolTipHandler(const QString& owner, int priority, SuToolTipHandler handler)
{
    Q_UNUSED(owner)
    Q_UNUSED(priority)
    Q_UNUSED(handler)
}

void SuTextViewer::removeToolTipHandler(const QString& owner)
{
    Q_UNUSED(owner)
}

void SuTextViewer::setFoldMarkers(const QList<SuFoldMarker>& markers)
{
    Q_UNUSED(markers)
}

void SuTextViewer::setFoldPreviewHighlighter(std::function<SuTextHighlightSpans(const QString& text)> highlighter)
{
    Q_UNUSED(highlighter)
}

QT_END_NAMESPACE
