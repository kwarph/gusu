// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsHistoryViewCreator.h"

#include "SuVcsCommitFilesModel.h"
#include "SuVcsHistoryModel.h"
#include "SuVcsHistoryView.h"

#include "PluginInfo.h"
#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuVcsDiffOpener.h"
#include "SuVcsDiffView.h"
#include "SuVcsService.h"
#include "SuVcsViewTypes.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwTableProxyModel.h>
#include <QcwTreeProxyModel.h>
#include <QcwWindow.h>

#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>

QT_BEGIN_NAMESPACE

QString SuVcsHistoryViewCreator::defaultWindowTitle() const
{
    return tr("History");
}

QIcon SuVcsHistoryViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::History);
}

bool SuVcsHistoryViewCreator::singleInstancePerWindow() const
{
    // One History view per window: the Git menu retargets it the way the reference IDE's view follows
    // the selected file.
    return true;
}

QcwView* SuVcsHistoryViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    auto* view = new SuVcsHistoryView { parent };

    auto* filesModel = new SuVcsCommitFilesModel { view };
    auto* filesProxy = new QcwTreeProxyModel { view };
    view->setFilesModel(filesModel, filesProxy);

    auto model = new SuVcsHistoryModel { view };
    auto* proxyModel = new QcwTableProxyModel([](int column)
    {
        return QcwTableDataType::String;
    }, view);

    if (!view->setupUi(model, proxyModel, false, false))
    {
        view->deleteLater();
        return nullptr;
    }

    view->setService(ensureService());
    view->setHighlightFunction([](const QString& path, const QString& text)
    {
        if (auto* provider = syntaxHighlightProviderForPath(path))
        {
            if (provider->supportsPath(path))
            {
                return provider->highlight(path, text);
            }
        }
        return SuTextHighlightSpans {};
    });

    // The History view only says which two sides the user wants; the creator owns the
    // window/tab wiring and opens the standalone comparison through the same opener as the
    // Changes panel and the Vcs commands.
    QObject::connect(view, &SuVcsHistoryView::compareRequested, view,
                     [view](const QString& root, const SuVcsHistoryView::CompareSide& left,
                            const SuVcsHistoryView::CompareSide& right)
    {
        auto* window = view->owningWindow();
        if (!window)
        {
            return;
        }
        SuVcsDiffView::Side leftSide { left.path, left.revision, left.revisionId };
        SuVcsDiffView::Side rightSide { right.path, right.revision, right.revisionId };
        SuVcsDiffOpener::open(window, pluginManager, QString(SuVcsViewTypes::DiffView), root, leftSide, rightSide);
    });

    QObject::connect(view, &SuVcsHistoryView::openVersionRequested, view,
                     [view](const QString& sourcePath, const QString& commitId, const QString& revisionLabel,
                            const QString& text, const QString& readOnlyReason)
    {
        auto* editors = SuServices::get<SuEditorService>();
        if (!editors)
        {
            return;
        }
        QWidget* origin =
            view->owningWindow() ? static_cast<QWidget*>(view->owningWindow()) : static_cast<QWidget*>(view);
        editors->openSnapshot(origin, sourcePath, commitId, revisionLabel, text, readOnlyReason);
    });

    QObject::connect(view, &SuVcsHistoryView::commitActionRequested, view,
                     [this, view](const QString& root, const QString& commitId, SuVcsCommitAction action)
    {
        auto* service = ensureService();
        if (!service)
        {
            postNotification(QcwNotification::Level::Warning, tr("Version control is not available."));
            return;
        }
        const quint64 id = service->requestPick({ root, commitId, action });
        mPendingPicks.insert(id, view);
    });

    QObject::connect(view, &SuVcsHistoryView::tagRequested, view,
                     [this, view](const QString& root, const QString& commitId)
    {
        auto* service = ensureService();
        if (!service)
        {
            postNotification(QcwNotification::Level::Warning, tr("Version control is not available."));
            return;
        }
        bool accepted = false;
        const QString name =
            QInputDialog::getText(view, tr("Create Tag"), tr("Tag name:"), QLineEdit::Normal, {}, &accepted).trimmed();
        if (!accepted || name.isEmpty())
        {
            return;
        }
        const quint64 id = service->requestCreateTag({ root, name, commitId });
        mPendingTags.insert(id, view);
    });

    if (args.size() >= 2)
    {
        view->setTarget(args.at(0).toString(), args.at(1).toString());
    }

    return view;
}

SuVcsService* SuVcsHistoryViewCreator::ensureService()
{
    if (!mService)
    {
        mService = SuServices::get<SuVcsService>();
        connectService();
    }
    return mService;
}

void SuVcsHistoryViewCreator::connectService()
{
    if (mConnected || !mService)
    {
        return;
    }
    mConnected = true;

    QObject::connect(mService.data(), &SuVcsService::pickFinished, this, [this](const SuVcsPickResult& result)
    {
        if (!mPendingPicks.contains(result.id))
        {
            return;
        }
        const QPointer<SuVcsHistoryView> view = mPendingPicks.take(result.id);
        if (!result.success)
        {
            if (!result.canceled && !result.error.isEmpty())
            {
                postNotification(QcwNotification::Level::Warning,
                                 (result.action == SuVcsCommitAction::Revert ? tr("Revert failed: %1") :
                                                                               tr("Cherry-pick failed: %1"))
                                     .arg(result.error));
            }
            return;
        }
        if (result.conflicts)
        {
            postNotification(QcwNotification::Level::Warning,
                             result.action == SuVcsCommitAction::Revert ?
                                 tr("Reverting %1 stopped with conflicts. Resolve them in the Changes panel, "
                                    "stage the result, then use Vcs > Continue Operation (or Abort Operation).")
                                     .arg(result.commitId.left(8)) :
                                 tr("Cherry-picking %1 stopped with conflicts. Resolve them in the Changes panel, "
                                    "stage the result, then use Vcs > Continue Operation (or Abort Operation).")
                                     .arg(result.commitId.left(8)));
            return;
        }
        postNotification(QcwNotification::Level::Information, result.action == SuVcsCommitAction::Revert ?
                                                                  tr("Reverted %1.").arg(result.commitId.left(8)) :
                                                                  tr("Cherry-picked %1.").arg(result.commitId.left(8)));
        if (view)
        {
            view->refresh();
        }
    });

    QObject::connect(mService.data(), &SuVcsService::tagFinished, this, [this](const SuVcsTagResult& result)
    {
        if (!mPendingTags.contains(result.id))
        {
            return;
        }
        const QPointer<SuVcsHistoryView> view = mPendingTags.take(result.id);
        if (!result.success)
        {
            if (!result.canceled && !result.error.isEmpty())
            {
                postNotification(QcwNotification::Level::Warning,
                                 tr("Creating tag %1 failed: %2").arg(result.name, result.error));
            }
            return;
        }
        postNotification(QcwNotification::Level::Information, tr("Created tag %1.").arg(result.name));
        if (view)
        {
            view->refresh();
        }
    });
}

void SuVcsHistoryViewCreator::postNotification(QcwNotification::Level level, const QString& text) const
{
    QcwNotification notification;
    notification.level = level;
    notification.title = tr("History");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

QCW_PLUGIN_IMPLEMENT(SuVcsHistoryViewCreator, SuVcsViewTypes::History)

QT_END_NAMESPACE
