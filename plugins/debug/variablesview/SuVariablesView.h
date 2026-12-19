// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"

#include <QMetaObject>
#include <QSet>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QTreeView;
class SuDebugSession;
class SuVariablesModel;

/**
 * @class SuVariablesView
 * @brief The Variables panel: a multi-column SuTreeView over SuVariablesModel.
 *
 * @details Locals and arguments are flat rows; a variable with an expandable value carries a
 * placeholder row, and expanding it asks SuDebugSession::requestVariables(). A same-frame stop
 * updates the model in place, so the visible tree does not rebuild. The view additionally keeps
 * the expanded name paths and restores them if a full rebuild happens (a frame/function change
 * clears that state). The SuTreeView base provides the filter bar, expand/collapse, column
 * configuration; the model and its proxy are created by the view creator.
 *
 * Double-clicking a row navigates: when the variable's name appears on the stopped line the
 * language service is asked for its declaration, otherwise the stopped line is revealed.
 */
class SuVariablesView : public SuTreeView
{
    Q_OBJECT
public:
    explicit SuVariablesView(QWidget* parent = nullptr);
    ~SuVariablesView() override;

    QTreeView* treeView() const;
    SuVariablesModel* variablesModel() const;

protected:
    bool postSetupUi() override;
    void retranslateUi() override;

private:
    void attachService();
    void attachSession();
    void openCurrentRow();
    void requestChildren(const QModelIndex& index);
    void requestDeclaration(const QString& path, int line, int column);
    void connectLanguageService();

    void connectExpansionTracking();
    void trackExpanded(const QModelIndex& index);
    void trackCollapsed(const QModelIndex& index);
    void scheduleRestoreExpansion();
    void restoreExpansion();
    void updateFrameKey();
    void resetExpansionState();
    QStringList pathForIndex(const QModelIndex& index) const;
    static QString encodePath(const QStringList& path);
    static QStringList decodePath(const QString& path);

private:
    SuVariablesModel* mModel { nullptr };
    SuDebugSession* mSession { nullptr };
    QSet<quint64> mPendingDefinitions;
    bool mLanguageConnected { false };

    /// Expanded variable rows, encoded as their name path (`entry`, `entry/groupId`). The names
    /// survive the new variablesReference values of the next stop, unlike the model indexes.
    QSet<QString> mExpandedPaths;
    QString mFrameKey;
    bool mRestoringExpansion { false };
    bool mRestoreScheduled { false };
    QMetaObject::Connection mScopesConnection;
    QMetaObject::Connection mFramesConnection;
};

QT_END_NAMESPACE
