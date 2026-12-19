// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProblemsViewCreator.h"

#include "PluginInfo.h"
#include "SuProblemsModel.h"
#include "SuProblemManager.h"
#include "SuProblemsTypes.h"
#include "SuProblemsView.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuEditorService.h"
#include "SuServices.h"

#include <QcwTableProxyModel.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuProblemsViewCreator, SuProblemsTypes::Problems)

QString SuProblemsViewCreator::defaultWindowTitle() const
{
    return tr("Problems");
}

QIcon SuProblemsViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewProblems);
}

bool SuProblemsViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuProblemsViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);
    ensureModel();

    auto* view = new SuProblemsView { parent };

    auto* proxy = new QcwTableProxyModel([](int column)
    {
        return column == SuProblemsModel::Line || column == SuProblemsModel::ColumnNumber ? QcwTableDataType::Int :
                                                                                            QcwTableDataType::String;
    }, view);

    if (!view->setupUi(mModel, proxy, true, false))
    {
        delete view;
        return nullptr;
    }

    // Problems owns no editor class: it asks the editor service at activation time, so a
    // deployment without editors still shows the list and a later/multi-window editor service
    // resolves the same way. The view is both the origin (its window) and the connection
    // context (the connection dies with the view).
    connect(view, &SuProblemsView::problemActivated, view, [view](const QString& path, int line, int column)
    {
        if (auto* service = SuServices::get<SuEditorService>())
        {
            service->openFileAt(view, path, qMax(1, line), qMax(1, column));
        }
    });

    // Clear is a store transaction, not a view filter: all Problems views and editor projections
    // drop the records, and no producer is asked to republish. The list stays empty until the
    // next build or language-server diagnostics arrive.
    connect(view, &SuProblemsView::clearRequested, view, []
    {
        problemManager->clearAll();
    });

    return view;
}

void SuProblemsViewCreator::ensureModel()
{
    if (!mModel)
    {
        mModel = new SuProblemsModel { this };
    }
    if (mSubscribed)
    {
        return;
    }

    const SuProblemsSnapshot snapshot = problemManager->snapshot();
    mModel->setProblems(snapshot.problems);
    mRevision = snapshot.revision;
    QObject::connect(problemManager, &SuProblemManager::changed, mModel, [this](const SuProblemsChange& change)
    {
        if (change.revision != mRevision + 1)
        {
            const SuProblemsSnapshot resync = problemManager->snapshot();
            mModel->setProblems(resync.problems);
            mRevision = resync.revision;
            return;
        }
        mModel->applyChange(change);
        mRevision = change.revision;
    });
    mSubscribed = true;
}

QT_END_NAMESPACE
