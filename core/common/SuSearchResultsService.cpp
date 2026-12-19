// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultsService.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

SuSearchResultsService::SuSearchResultsService(QObject* parent) :
    QObject { parent }
{
}

SuSearchResultsService::~SuSearchResultsService() = default;

QString suSearchWindowId(const QcwWindow* window)
{
    if (!window)
    {
        return {};
    }

    const QString id = window->id();
    if (!id.isEmpty())
    {
        return id;
    }

    // Tests and unusual embedders can build a window without an id; the address still gives
    // every window its own session, and the view computes the same key from the same window.
    return QStringLiteral("window:%1").arg(reinterpret_cast<quintptr>(window), 0, 16);
}

QT_END_NAMESPACE
