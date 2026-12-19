// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuFindInFilesEngine.h"
#include "SuSearchResultsService.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE

class QThread;
class QWidget;

Q_DECLARE_METATYPE(SuFindInFilesQuery)

/**
 * @class SuFindInFilesController
 * @brief The GUI-side owner of one Find in Files search and its worker thread.
 *
 * @details The dialog builds a query and calls start(). The controller snapshots the modified
 * open buffers into the query, opens a streaming session through SuSearchResultsService,
 * queues the query to SuFindInFilesEngine on a dedicated thread, fills display paths on the
 * GUI thread, and forwards batches back to the service. Cancel is cooperative and reaches the
 * worker through the engine's atomic flag; the engine always reports a final status, which the
 * controller turns into endSearch().
 *
 * One controller belongs to one window's dialog and is reused for successive searches. The
 * worker thread is created once and reused; the controller destructor cancels and joins it.
 */
class SuFindInFilesController : public QObject
{
    Q_OBJECT
public:
    explicit SuFindInFilesController(QWidget* origin, QObject* parent = nullptr);
    ~SuFindInFilesController() override;

    bool isRunning() const;

    /// Starts a new streaming search. The title is shown in the panel status line; @p options
    /// decides whether the panel offers a replace field when the search finishes.
    void start(const SuFindInFilesQuery& query, const QString& title, const SuSearchOptions& options = {});

    /// Asks the running search to stop; the final status arrives through searchFinished().
    void cancel();

signals:
    void startRequested(const SuFindInFilesQuery& query);
    void searchStarted();
    void searchCancelling();
    void searchFinished(const SuFindInFilesFinish& finish);
    void searchFailed(const QString& message);

private:
    void onBatch(const QList<SuSearchMatch>& batch);
    void onFinished(const SuFindInFilesFinish& finish);
    void handleSuperseded();
    QString displayPathFor(const QString& path);

    QPointer<QWidget> mOrigin;
    QThread* mThread { nullptr };
    SuFindInFilesEngine* mEngine { nullptr };
    SuSearchSession mSession { 0 };
    bool mRunning { false };
    bool mCancelRequested { false };
    QHash<QString, QString> mDisplayPaths;
    QList<SuSearchMatch> mMatches;
};

QT_END_NAMESPACE
