// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuIdeWindow.h"

#include <QList>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QAction;
class QComboBox;
class QLabel;
class SuEditor;

/**
 * @class SuPythonWindow
 * @brief The Python IDE profile window: SuIdeWindow with the Python perspectives.
 *
 * @details Python has no build phase, so the window omits the Build menu and its toolbar
 * controls. The Run menu's primary action runs the current Python file; saved run configurations
 * are available from the menu and from the Python Run Configurations view. The main-toolbar
 * selector writes the active project's interpreter.
 */
class SuPythonWindow : public SuIdeWindow
{
    Q_OBJECT

public:
    explicit SuPythonWindow(QWidget* parent = nullptr);

protected:
    QString welcomeSummary() const override;
    void postSetupUi() override;
    void retranslateUi() override;
    QLatin1String defaultPerspectiveType() const override;
    QLatin1String debugPerspectiveType() const override;
    QString buildSettingsPagePrefix() const override;
    QString runActionLabel() const override;
    bool canRunDefault() const override;
    void runDefault() override;
    void addProfileToolBarItems(QToolBar* toolbar) override;

private:
    void registerPythonCommands();
    void registerRunConfigurationMenu();
    void fillRunConfigurationMenu();
    void buildInterpreterSelector(QToolBar* toolbar);
    void updateInterpreterSelector();
    void interpreterSelected(int index);
    void showExecutionError(const QString& error);
    void showStatus(const QString& message);
    SuEditor* activePythonEditor() const;

    QComboBox* mInterpreterCombo { nullptr };
    QLabel* mInterpreterLabel { nullptr };
    QList<QPointer<QAction>> mSavedConfigurationActions;
    bool mPythonCommandsRegistered { false };
    QString mScannedProjectDirectory;
};

QT_END_NAMESPACE
