// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindInFilesController.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextEncoding.h"

#include <QDir>
#include <QThread>

QT_BEGIN_NAMESPACE

SuFindInFilesController::SuFindInFilesController(QWidget* origin, QObject* parent) :
    QObject { parent }, mOrigin { origin }
{
    qRegisterMetaType<SuFindInFilesQuery>("SuFindInFilesQuery");
    qRegisterMetaType<QList<SuSearchMatch>>("QList<SuSearchMatch>");
    qRegisterMetaType<SuFindInFilesFinish>("SuFindInFilesFinish");

    mThread = new QThread { this };
    mEngine = new SuFindInFilesEngine;
    mEngine->moveToThread(mThread);

    connect(this, &SuFindInFilesController::startRequested, mEngine, &SuFindInFilesEngine::execute);
    connect(mEngine, &SuFindInFilesEngine::batchReady, this, &SuFindInFilesController::onBatch);
    connect(mEngine, &SuFindInFilesEngine::finished, this, &SuFindInFilesController::onFinished);

    mThread->start();
}

SuFindInFilesController::~SuFindInFilesController()
{
    if (mEngine)
    {
        mEngine->requestCancel();
    }

    if (mThread)
    {
        mThread->quit();
        mThread->wait();
    }

    // The queued finished() event is not delivered while the controller is being destroyed,
    // so close the panel session here as well. The service ignores an unknown session (for
    // example when the panel was already destroyed).
    if (mSession != 0)
    {
        if (auto* service = SuServices::get<SuSearchResultsService>())
        {
            SuSearchEnd end;
            end.reason = SuSearchEnd::Reason::Cancelled;
            service->endSearch(mSession, end);
        }
        mSession = 0;
    }

    delete mEngine;
    mEngine = nullptr;
}

bool SuFindInFilesController::isRunning() const
{
    return mRunning;
}

void SuFindInFilesController::start(const SuFindInFilesQuery& query,
                                    const QString& title,
                                    const SuSearchOptions& options)
{
    if (mRunning)
    {
        emit searchFailed(tr("A search is already running."));
        return;
    }

    auto* service = SuServices::get<SuSearchResultsService>();
    if (!service)
    {
        emit searchFailed(tr("The search results view is not available."));
        return;
    }

    SuFindInFilesQuery effective = query;

    // The worker threads must not read the project manager or QSettings. Capture the project
    // encoding rules once and hand the scanner a pure resolver over that snapshot.
    const SuTextEncoding::Snapshot encodingSnapshot = SuTextEncoding::snapshot();
    effective.encodingForPath = [encodingSnapshot](const QString& path)
    {
        return SuTextEncoding::encodingForPath(encodingSnapshot, path);
    };

    // Modified editors are searched from their in-memory text, not from the stale file on
    // disk. The snapshot is taken here, on the GUI thread, before the worker starts. It covers
    // every open editor because the scope may be an exact file list rather than project roots.
    mMatches.clear();
    if (auto* editors = SuServices::get<SuEditorService>())
    {
        for (SuEditor* editor : editors->openEditors())
        {
            if (editor && editor->isModified() && !editor->filePath().isEmpty())
            {
                effective.bufferOverrides.insert(QDir::cleanPath(editor->filePath()), editor->text());
            }
        }
    }

    const QPointer<SuFindInFilesController> guard { this };
    mSession = service->beginSearch(mOrigin, title, options, [guard]()
    {
        if (guard)
        {
            guard->handleSuperseded();
        }
    });
    if (mSession == 0)
    {
        emit searchFailed(tr("The search results view is not available."));
        return;
    }

    mDisplayPaths.clear();
    mCancelRequested = false;
    mRunning = true;
    if (mEngine)
    {
        // The engine is reused; clear any cancel left by the previous search before the new
        // query is queued. A Cancel after this point must survive into the worker.
        mEngine->resetCancel();
    }
    emit searchStarted();
    emit startRequested(effective);
}

void SuFindInFilesController::handleSuperseded()
{
    if (mRunning)
    {
        cancel();
        return;
    }

    if (!mMatches.isEmpty())
    {
        mMatches.clear();
    }
}

void SuFindInFilesController::cancel()
{
    if (!mRunning || mCancelRequested)
    {
        return;
    }

    mCancelRequested = true;
    if (mEngine)
    {
        mEngine->requestCancel();
    }
    emit searchCancelling();
}

void SuFindInFilesController::onBatch(const QList<SuSearchMatch>& batch)
{
    if (mSession == 0 || batch.isEmpty())
    {
        return;
    }

    QList<SuSearchMatch> resolved = batch;
    for (SuSearchMatch& match : resolved)
    {
        if (!match.path.isEmpty() && match.displayPath.isEmpty())
        {
            match.displayPath = displayPathFor(match.path);
        }
    }
    mMatches += resolved;

    if (auto* service = SuServices::get<SuSearchResultsService>())
    {
        service->appendSearchMatches(mSession, resolved);
    }
}

void SuFindInFilesController::onFinished(const SuFindInFilesFinish& finish)
{
    if (!mRunning)
    {
        return;
    }

    if (mSession != 0)
    {
        if (auto* service = SuServices::get<SuSearchResultsService>())
        {
            service->endSearch(mSession, finish.end);
        }
        mSession = 0;
    }

    mRunning = false;
    mCancelRequested = false;
    if (finish.end.reason != SuSearchEnd::Reason::Completed)
    {
        mMatches.clear();
    }
    emit searchFinished(finish);
}

QString SuFindInFilesController::displayPathFor(const QString& path)
{
    const auto known = mDisplayPaths.constFind(path);
    if (known != mDisplayPaths.constEnd())
    {
        return known.value();
    }

    const QString display = projectManager->displayPathFor(path);
    mDisplayPaths.insert(path, display);
    return display;
}

QT_END_NAMESPACE
