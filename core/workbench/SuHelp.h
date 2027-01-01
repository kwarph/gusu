// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QUrl>

QT_BEGIN_NAMESPACE

class QWidget;

/// Application help links shared by the Help menu and the About dialog.
namespace SuHelp
{
/// The installed HTML user manual when present, otherwise the published online manual.
GUSU_EXPORT QUrl userManualUrl();

/// The project's public source repository.
GUSU_EXPORT QUrl projectUrl();

/// The project's public issue tracker.
GUSU_EXPORT QUrl issueTrackerUrl();

/// Opens userManualUrl() with the desktop's URL handler. Returns false and reports the failure
/// when the URL handler rejects it.
GUSU_EXPORT bool openUserManual(QWidget* parent = nullptr);
} // namespace SuHelp

QT_END_NAMESPACE
