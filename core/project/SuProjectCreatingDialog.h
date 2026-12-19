// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include <QcwNavigationContentDialog.h>

#include <functional>

QT_BEGIN_NAMESPACE

class SuProjectCreatingDialogPrivate;
class SuProjectCreator;

/**
 * @class SuProjectCreatingDialog
 * @brief Chooses a project type and runs its creation/addition panel.
 *
 * @details The left tree groups the registered SuProjectCreator plugins by
 * SuProjectCreator::projectCategory(); selecting a type shows the panel returned by
 * SuProjectCreator::createCreatingPanel() on the right. A filter narrows the tree. The Create
 * button stays disabled until the current panel reports through readyToCreate() that all
 * checks pass. The panel creates a new project or adds an existing project, hands the
 * result to SuProjectManager::add() and closes the dialog only when that call succeeds.
 *
 * An IDE profile passes CreatorFilter to show only the project types it owns. An empty
 * filter accepts every registered creator.
 *
 * Panels are created lazily and kept for the lifetime of the dialog, so switching types does
 * not discard what the user already entered.
 */
class GUSU_EXPORT SuProjectCreatingDialog : public QcwNavigationContentDialog
{
    Q_OBJECT
public:
    using CreatorFilter = std::function<bool(const SuProjectCreator*)>;

    explicit SuProjectCreatingDialog(QWidget* parent = nullptr, CreatorFilter filter = {});
    ~SuProjectCreatingDialog() override;

private:
    SuProjectCreatingDialogPrivate* impl;
};

QT_END_NAMESPACE
