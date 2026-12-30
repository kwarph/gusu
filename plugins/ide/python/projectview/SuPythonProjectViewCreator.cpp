// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonProjectViewCreator.h"
#include "SuPythonProjectView.h"
#include "SuProjectFilters.h"
#include "SuProjectBuildFileSync.h"
#include "SuProjectModel.h"
#include "SuEditorService.h"
#include "SuServices.h"
#include "SuProjectProxyModel.h"
#include "SuVcsProjectDecoration.h"
#include "PluginInfo.h"
#include "SuPythonViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

QT_BEGIN_NAMESPACE

QString SuPythonProjectViewCreator::defaultWindowTitle() const
{
    return tr("Python Projects");
}

QIcon SuPythonProjectViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewProject);
}

QcwView* SuPythonProjectViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);

    if (!mModel)
    {
        mModel = new SuProjectModel { this };
        // The adapter is process-wide with the model. A deployment without the VCS service
        // simply leaves it inert; the project tree itself does not know about VCS.
        new SuVcsProjectDecoration { mModel, nullptr, mModel };
    }

    auto* view = new SuPythonProjectView { parent };

    // The project tree is shared by every window and owns the rows; the proxy and its hard
    // filter state belong to this view alone, so each window filters independently and keeps
    // the configuration in its own saved view state.
    auto* filterState = new SuProjectFilterState { view };
    QHash<QString, bool> enabledFilters = filterState->enabledItems();
    enabledFilters.insert(QStringLiteral("pythonCaches"), true);
    filterState->apply(enabledFilters, {});
    if (!view->setupUi(mModel, new SuProjectProxyModel { filterState, view }, false, true, true))
    {
        view->deleteLater();
        return nullptr;
    }

    // The tree only announces the activation; the editor service decides which tab opens and in
    // which window. Wiring here, rather than in the view, keeps the tree unaware of editors.
    connect(view, &SuProjectView::fileActivated, view, [view](const QString& path)
    {
        if (auto* service = SuServices::get<SuEditorService>())
        {
            service->openFile(view, path);
        }
    });

    connect(view, &SuProjectView::fileActivatedWith, view, [view](const QString& path, const QString& editorType)
    {
        if (auto* service = SuServices::get<SuEditorService>())
        {
            service->openFileWithEditor(view, path, editorType);
        }
    });

    // Rename/delete/move from the tree report through the sink, so an open file follows its
    // path and unsaved buffers are asked about before the file is removed.
    view->setPathChangeSink(SuServices::get<SuEditorService>());

    // The same operations also feed the build-file synchronizer (null when the CMake plugin is
    // not deployed); it backs Add Existing Files... and keeps target source lists current.
    view->setResourceSync(SuServices::get<SuProjectBuildFileSync>());

    return view;
}

QCW_PLUGIN_IMPLEMENT(SuPythonProjectViewCreator, SuPythonViewTypes::ProjectView)

QT_END_NAMESPACE
