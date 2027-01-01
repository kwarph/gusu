// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwWindow.h>

#include <QList>

QT_BEGIN_NAMESPACE

class QMenu;

class SuNavigationHistory;
class SuWelcomePage;
struct SuNavigationEntry;
class SuWindowPrivate;

class GUSU_EXPORT SuWindow : public QcwWindow
{
    Q_OBJECT
public:
    explicit SuWindow(QWidget* parent = nullptr);
    ~SuWindow() override;

    /// The application's File > New submenu. It is shared with views that offer New in a
    /// context menu, so both expose the same contributed commands.
    QMenu* newMenu() const;

    /// The files in the persistent Open Recent Files list, newest first.
    QStringList recentFiles() const;

    /// Opens @p path through the same existence-checked path as File > Open Recent Files.
    void openRecentFile(const QString& path);

protected:
    QcwTabFolder* createSharedFolder() override;
    void postSetupUi() override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void retranslateUi() override;

    /// One-line product summary shown on the shared-folder welcome page.
    virtual QString welcomeSummary() const;

    /// The Vcs menu's insertion point for derived windows that add menus of their own.
    QMenu* navigateMenu() const;

    /// The window's navigation history, for derived windows that build their own toolbar.
    SuNavigationHistory* navigationHistory() const;

    /// Fills @p menu with recent navigation entries; used by the Navigate submenus and a
    /// derived window's toolbar menus. Every entry replays its exact line/column.
    void fillNavigateList(QMenu* menu, const QList<SuNavigationEntry>& entries);

    /// Fills a Back/Forward pulldown with entries in the reference IDE's restore order (nearest first).
    /// Adjacent entries in one file collapse into "<path> (N locations)".
    void fillHistoryMenu(QMenu* menu, const QList<SuNavigationEntry>& entries, bool forward);

private:
    SuWindowPrivate* impl;
    friend class SuWindowPrivate;
    friend class SuWelcomePage;
};

QT_END_NAMESPACE
