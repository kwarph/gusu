// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwView.h>

#include <QList>
#include <QMetaObject>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QAction;
class QTreeWidget;
class QToolBar;
class SuProject;
struct SuPythonRunConfiguration;

/**
 * @class SuPythonRunConfigurationsView
 * @brief The Python profile's saved run/debug configurations for the active project.
 *
 * @details Replaces the build-artifact Executables view in the Python perspectives. The list
 * is read from the project's `run/python/configurations` setting; Run and Debug start a
 * selected configuration through the same launcher as the editor actions. The two "current
 * file" actions delegate to the window's Run/Debug commands.
 */
class SuPythonRunConfigurationsView : public QcwView
{
    Q_OBJECT

public:
    explicit SuPythonRunConfigurationsView(QWidget* parent = nullptr);

    QToolBar* topRightToolBar() const override;

public slots:
    /// Reloads the active project's configurations; the project interpreter column is refreshed.
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;
    void retranslateUi() override;

private:
    void buildUi();
    void buildActions();
    void attachToWindow();
    void attachProjectViews();
    void updateActions();
    SuProject* activeProject() const;
    QString selectedConfigurationId() const;
    void selectConfiguration(const QString& id);
    void addConfiguration();
    void editSelected();
    void removeSelected();
    void runSelected(bool debug);
    void runCurrentFile(bool debug);
    void showContextMenu(const QPoint& position);
    void showStatus(const QString& message);

    QToolBar* mToolBar { nullptr };
    QTreeWidget* mTree { nullptr };
    QAction* mRunAction { nullptr };
    QAction* mDebugAction { nullptr };
    QAction* mRunCurrentAction { nullptr };
    QAction* mDebugCurrentAction { nullptr };
    QAction* mAddAction { nullptr };
    QAction* mEditAction { nullptr };
    QAction* mRemoveAction { nullptr };
    QPointer<QcwWindow> mAttachedWindow;
    QList<QMetaObject::Connection> mWindowConnections;
    QList<QMetaObject::Connection> mProjectViewConnections;
};

QT_END_NAMESPACE
