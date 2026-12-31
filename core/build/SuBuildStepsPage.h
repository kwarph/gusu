// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class SuProject;
class SuBuildStepsPagePrivate;

/**
 * @class SuBuildStepsPage
 * @brief Project page that edits one build configuration's steps for every build action.
 *
 * @details The page follows the reference IDE's Projects > Build Settings: a configuration selector,
 * then one tab per action (Configure, Build, Install, Clean), each an ordered list whose first
 * entry is the build system's own command (the System step) and whose remaining entries are
 * user commands. A details form edits the selected step. All four lists are stored as one JSON
 * object in `build/configuration/<id>/steps`; every edit is written immediately, like the other
 * gusu preference pages.
 *
 * The page is registered below the build system it belongs to (`cpp/build/systems/cmake/steps`
 * for CMake projects, `rust/build/systems/cargo/steps` for Cargo), because its System rows show
 * that system's configure/build/install/clean commands. It never knows the system id itself.
 *
 * Page keys: `build/configuration/<id>/steps` (project INI) and `build/activeConfiguration`
 * when the selector switches the project's active configuration.
 */
class GUSU_EXPORT SuBuildStepsPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuBuildStepsPage(const QString& group, SuProject* project = nullptr, QWidget* parent = nullptr);
    ~SuBuildStepsPage() override;

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    SuBuildStepsPagePrivate* impl;
};

QT_END_NAMESPACE
