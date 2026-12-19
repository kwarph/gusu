// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDialog>

QT_BEGIN_NAMESPACE

class QTabWidget;

/**
 * @class SuAboutDialog
 * @brief The Help > About dialog: application identity, version details and loaded plugins.
 *
 * @details The About tab shows the application icon, display name, version, Qt runtime/build
 * versions, platform, license and source repository, with buttons to the user manual and to copy
 * the version summary. The Plugins tab lists the loaded plugins grouped by category. The same
 * dialog serves Help > About Plugins, opening on the Plugins tab.
 */
class GUSU_EXPORT SuAboutDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Tab
    {
        About,
        Plugins
    };

    explicit SuAboutDialog(QWidget* parent = nullptr, Tab initialTab = Tab::About);

    QTabWidget* tabs() const;

private:
    QWidget* createAboutPage();
    QWidget* createPluginsPage();
    QString versionInfoText() const;

    QTabWidget* mTabs { nullptr };
};

QT_END_NAMESPACE
