// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultsViewCreator.h"

#include "PluginInfo.h"
#include "SuEditorService.h"
#include "SuSearchResultApplier.h"
#include "SuSearchResultsService.h"
#include "SuSearchResultsTypes.h"
#include "SuSearchResultsModel.h"
#include "SuSearchResultsView.h"
#include "SuSearchTypes.h"
#include "SuSelectionKeys.h"
#include "SuServices.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>
#include <QcwTreeProxyModel.h>

#include <QDir>

#include <memory>

QT_BEGIN_NAMESPACE

QString SuSearchResultsViewCreator::defaultWindowTitle() const
{
    return tr("Search Results");
}

QIcon SuSearchResultsViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewSearch);
}

bool SuSearchResultsViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuSearchResultsViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuSearchResultsView { parent };
    auto* model = new SuSearchResultsModel { view };
    auto proxyModel = new QcwTreeProxyModel { view };
    if (!view->setupUi(model, proxyModel, false, true, false))
    {
        delete view;
        return nullptr;
    }

    // The service owns the session and an editor may not depend on it, so the panel republishes
    // the hits of the file the current editor shows; the editor paints them under its own
    // decoration owner. Republishing happens when the result is reset (resultChanged, including
    // an empty result or a clear), when a streamed batch changes the model, and when the current
    // editor changes, because each one changes what the open file should show.
    //
    // Focusing the panel or another non-editor view clears CurrentEditorTopic. Keep the last
    // editor path remembered: a clear must still reach the editor that is showing the hits, and
    // a new result should keep decorating it until another editor becomes current.
    auto lastEditorPath = std::make_shared<QString>();
    const auto publishMatchesForCurrentEditor = [view, model, lastEditorPath]()
    {
        QcwWindow* window = view->owningWindow();
        QcwTopicService* topics = window ? window->topicService() : nullptr;
        if (!topics)
        {
            return;
        }

        const QVariantMap activation = topics->current(QString(SuSelectionKeys::CurrentEditorTopic));
        QString path = activation.value(QString(SuSelectionKeys::Path)).toString();
        if (path.isEmpty())
        {
            path = *lastEditorPath;
        }
        else
        {
            *lastEditorPath = path;
        }
        if (path.isEmpty())
        {
            return;
        }

        // Coordinates leave the panel as 1-based line/column, the convention the navigation
        // contract already uses; the model keeps them zero-based.
        const QString cleanPath = QDir::cleanPath(path);
        QVariantList ranges;
        for (const SuSearchMatch& match : model->allMatches())
        {
            if (QDir::cleanPath(match.path) != cleanPath)
            {
                continue;
            }
            // QVariant(QVariantList) is required here: Qt's QList::append(const QList<T>&)
            // would flatten the quadruple into four separate variants.
            ranges.append(QVariant { QVariantList { match.range.start.line + 1, match.range.start.character + 1,
                                                    match.range.end.line + 1, match.range.end.character + 1 } });
        }

        QVariantMap payload;
        payload.insert(QString(SuSearchTopics::Path), path);
        payload.insert(QString(SuSearchTopics::Ranges), ranges);
        topics->publish(QString(SuSearchTopics::Matches), payload);
    };

    QObject::connect(view, &SuSearchResultsView::resultChanged, view, publishMatchesForCurrentEditor);
    QObject::connect(model, &QAbstractItemModel::modelReset, view, publishMatchesForCurrentEditor);
    QObject::connect(model, &QAbstractItemModel::rowsInserted, view, publishMatchesForCurrentEditor);
    QObject::connect(model, &QAbstractItemModel::dataChanged, view, publishMatchesForCurrentEditor);
    view->subscribeWindowTopic(QString(SuSelectionKeys::CurrentEditorTopic),
                               [publishMatchesForCurrentEditor](const QVariantMap&)
    {
        publishMatchesForCurrentEditor();
    });

    // Cancel is panel UI, not engine policy: the creator forwards it through the contract and
    // the service implementation reaches the active producer's callback.
    connect(view, &SuSearchResultsView::cancelRequested, view, [view]()
    {
        if (auto* service = SuServices::get<SuSearchResultsService>())
        {
            service->cancelSearch(view);
        }
    });

    // The panel owns no editor class: it reports the activated match and this wiring asks the
    // editor service for the tab, so the search plugin knows no editor plugin either.
    connect(view, &SuSearchResultsView::matchActivated, view,
            [view](const QString& path, int line, int column, int endLine, int endColumn, const QString& matchedText)
    {
        if (auto* service = SuServices::get<SuEditorService>())
        {
            service->openFileRange(view, path, qMax(1, line), qMax(1, column), qMax(1, endLine), qMax(1, endColumn),
                                   matchedText);
        }
    });

    // Rename and Replace are one operation over the shown result: the panel hands over the
    // entered text and the creator applies it through the shared applier. The panel itself
    // stays editor-agnostic, and the same two-phase path serves both operations.
    connect(view, &SuSearchResultsView::applyRequested, view, [view](const QString& replacement)
    {
        // Without the editor service an open, modified buffer cannot be found, so the applier
        // would edit the stale disk copy behind it. Refuse rather than risk that.
        if (!SuServices::get<SuEditorService>())
        {
            QcwNotification notification;
            notification.level = QcwNotification::Level::Warning;
            notification.title = SuSearchResultsView::tr("Search Results");
            notification.text = SuSearchResultsView::tr("The editor service is not available.");
            notificationManager->post(notification);
            return;
        }

        const SuSearchOptions options = view->searchOptions();
        const bool atomic = options.transform == SuSearchTransform::Rename;
        const SuSearchApplyResult applied = SuSearchResultApplier::apply(view->matches(), replacement, atomic);

        QString summary;
        if (applied.aborted)
        {
            summary = SuSearchResultsView::tr("Nothing was changed");
            if (!applied.failures.isEmpty())
            {
                summary += QStringLiteral(": ") + applied.failures.first();
            }
        }
        else
        {
            summary = SuSearchResultsView::tr("Changed %1 occurrence(s) in %2 file(s)")
                          .arg(applied.editsApplied)
                          .arg(applied.filesChanged);
            if (applied.editsSkipped > 0)
            {
                summary +=
                    QStringLiteral(", ") +
                    SuSearchResultsView::tr("%1 occurrence(s) skipped; their text changed").arg(applied.editsSkipped);
            }
        }

        // A successful apply invalidates the snapshot (the old text is gone), so the row stays
        // disabled until the next search. An aborted/failed one stays editable: the user may
        // re-run the search and apply again.
        view->setTransformResult(summary, !applied.aborted && applied.editsApplied > 0);

        if (applied.aborted || !applied.failures.isEmpty())
        {
            QcwNotification notification;
            notification.level = QcwNotification::Level::Warning;
            notification.title = SuSearchResultsView::tr("Search Results");
            notification.text =
                QStringList { summary, applied.failures.join(QLatin1Char('\n')) }.join(QLatin1Char('\n'));
            notificationManager->post(notification);
        }
    });

    // Results are deliberately not persisted: a restored layout or a recreated panel starts
    // empty and only a live search fills it. This keeps the Search Results panel a snapshot of
    // the current session instead of replaying an old search after a restart.

    return view;
}

QCW_PLUGIN_IMPLEMENT(SuSearchResultsViewCreator, "gusu.SuSearchResultsView")

QT_END_NAMESPACE
