// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuRunTypes.h"

#include <QcwView.h>

#include <QHash>
#include <QPointer>

#include <functional>

QT_BEGIN_NAMESPACE

class QAction;
class QLabel;
class QToolBar;
class QcwTabFolder;
class SuBuildGate;
class SuDebugService;
class SuRunConsole;
class SuRunService;

/**
 * @class SuRunConsoleHost
 * @brief Per-window host for run console pages: one tab page per run.
 *
 * @details The host filters SuRunService events by the run's origin window id, owns the page
 * tabs, reuses a finished page for an identical run key, caps finished history and asks before
 * closing pages or the host while a process is still active. It stores no window pointer.
 */
class SuRunConsoleHost : public QcwView
{
    Q_OBJECT
public:
    explicit SuRunConsoleHost(QWidget* parent = nullptr);
    ~SuRunConsoleHost() override;

    QToolBar* topRightToolBar() const override;
    void canClose(const std::function<void(bool)>& callback) override;

    int pageCount() const;
    QString runIdAt(int index) const;
    bool isPageActive(int index) const;

signals:
    void runStopRequested(const QString& runId);

protected:
    void retranslateUi() override;
    void showEvent(QShowEvent* event) override;

private:
    struct Page
    {
        SuRunConsole* console { nullptr };
        SuRunInfo info;
        QString runId;
        QString reuseKey;
        QString title;
        bool active { false };
        /// True for the debuggee page: its process is owned by SuDebugService, not by a run.
        bool isDebug { false };
        SuRunState state { SuRunState::Starting };
        QDateTime finishedAt;
    };

    void doRetranslateUi();

    void attachService();
    void onStarted(const SuRunInfo& info);
    void onOutput(const SuRunOutput& output);
    void onStateChanged(const QString& runId, SuRunState state);
    void onFinished(const SuRunResult& result);

    void onDebugSessionStarted();
    void onDebugSessionEnded();
    void onDebugOutput(const QString& category, const QString& text);

    Page* pageForRun(const QString& runId) const;
    Page* pageForConsole(QWidget* widget) const;
    Page* currentPage() const;
    int currentTabIndex() const;
    void createPage(const SuRunInfo& info, const QString& key);
    void reusePage(Page* page, const SuRunInfo& info);
    void removePage(Page* page, bool terminate);
    void closePage(int tabIndex);
    void retireFinishedPages();
    void rerunCurrentPage();
    void startRerun(Page* page);
    SuBuildGate* launchGate();
    void updateTabStatus(Page* page);
    void updateToolBar();
    void showStatus(const QString& message);
    QString uniqueTitle(const QString& base, const Page* except = nullptr) const;
    static QString reuseKeyFor(const SuRunInfo& info);
    static QString pageTitleFor(const SuRunInfo& info);
    static void appendResultMarker(SuRunConsole* console, const SuRunResult& result);

    QcwTabFolder* mTabs { nullptr };
    QLabel* mPlaceholder { nullptr };
    QToolBar* mToolBar { nullptr };
    QAction* mRunAction { nullptr };
    QAction* mStopAction { nullptr };
    QAction* mClearAction { nullptr };
    QAction* mClosePageAction { nullptr };
    QAction* mWordWrapAction { nullptr };
    QPointer<SuRunService> mService;
    QPointer<SuDebugService> mDebug;
    SuBuildGate* mLaunchGate { nullptr };
    QList<Page*> mPages;
    QHash<QString, Page*> mPageByRun;
    QHash<SuRunConsole*, Page*> mPageByConsole;
    Page* mDebugPage { nullptr };
};

QT_END_NAMESPACE
