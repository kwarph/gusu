// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The language-neutral Outline view: it follows the selection topic, installs the current
// editor's model, maps the cursor onto a row, navigates through the editor and falls back to
// its empty model when the model goes away.

#include "TestPluginPaths.h"
#include "SuEditorService.h"
#include "SuOutlineEntry.h"
#include "SuOutlineFilterItem.h"
#include "SuOutlineModel.h"
#include "SuOutlineProxyModel.h"
#include "SuSelectionKeys.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTreeView.h"
#include "SuTextViewer.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QItemSelectionModel>
#include <QMetaObject>
#include <QPointer>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextStream>
#include <QToolBar>
#include <QTreeView>
#include <QVariantMap>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwView.h>
#include <QcwViewCreator.h>

#include <memory>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

class TestEditor : public SuTextEditor
{
public:
    explicit TestEditor(QWidget* parent = nullptr) :
        SuTextEditor { parent }
    {
    }

    SuOutlineProxyModel* createOutlineModel() override
    {
        auto* proxy = new SuOutlineProxyModel { this };
        proxy->setSourceModel(new SuOutlineModel { proxy });
        mModel = proxy;
        return proxy;
    }

    QPointer<SuOutlineProxyModel> model() const
    {
        return mModel;
    }

private:
    QPointer<SuOutlineProxyModel> mModel;
};

QVariantMap selectionPayload(const QString& path, int position, int anchor)
{
    QVariantMap payload;
    payload.insert(QString(SuSelectionKeys::Kind), QString(SuSelectionKeys::TextKind));
    payload.insert(QString(SuSelectionKeys::Path), path);
    payload.insert(QString(SuSelectionKeys::Position), position);
    payload.insert(QString(SuSelectionKeys::Anchor), anchor);
    return payload;
}

void follow(QcwView* view, const QVariantMap& payload)
{
    QMetaObject::invokeMethod(view, "followSelection", Qt::DirectConnection, Q_ARG(QVariantMap, payload));
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-outline-view-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsoutline")),
          QStringLiteral("the outline plugin loads"));

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuOutlineView"));
    check(creator != nullptr, QStringLiteral("the Outline view creator is registered"));
    if (!creator)
    {
        return 1;
    }

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/a.cpp");
    const QByteArray text { "// main docs\nint main()\n    // local docs\n    int local;\n" };
    check(writeFile(path, text), QStringLiteral("the fixture is written"));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts"));

    TestEditor editor;
    editor.openPath(path);
    auto* viewer = editor.findChild<SuTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the editor has a viewer"));
    if (auto* service = SuServices::get<SuEditorService>())
    {
        service->trackEditor(&editor);
    }

    SuOutlineProxyModel* model = editor.outlineModel();
    check(model != nullptr, QStringLiteral("the editor provides an outline model"));
    auto* source = qobject_cast<SuOutlineModel*>(model->sourceModel());
    check(source != nullptr, QStringLiteral("the outline model has a source model"));
    if (!model || !source || !viewer)
    {
        return 1;
    }

    SuOutlineFilterItem functions;
    functions.name = QStringLiteral("Functions");
    functions.settingKey = QLatin1String("gusu/outline-test/outline/functions");
    model->setFilterItems({ functions });

    QcwView* view = creator->create(nullptr, true, {});
    check(view != nullptr, QStringLiteral("the creator builds an Outline view"));
    if (!view)
    {
        return 1;
    }

    auto* tree = view->findChild<QTreeView*>();
    check(tree != nullptr, QStringLiteral("the view is a tree view"));
    if (!tree)
    {
        return 1;
    }

    QAbstractItemModel* emptyModel = tree->model();
    check(emptyModel != nullptr && emptyModel != model, QStringLiteral("the view starts on the creator's empty model"));

    check(view->focusProxy() == tree, QStringLiteral("the tree is the view's focus proxy"));

    const QAction* expandAll = nullptr;
    for (QAction* action : view->topRightToolBar()->actions())
    {
        if (action->text() == QStringLiteral("Expand All"))
        {
            expandAll = action;
        }
    }
    check(expandAll != nullptr && expandAll->shortcuts().contains(QKeySequence("X,A")) &&
              expandAll->shortcuts().contains(QKeySequence("Ctrl+Shift+E")),
          QStringLiteral("Expand All has the tree-local shortcuts"));
    check(expandAll != nullptr && expandAll->shortcutContext() == Qt::WidgetWithChildrenShortcut,
          QStringLiteral("Expand All is scoped to the focused tree"));

    const QAction* collapseAll = nullptr;
    for (QAction* action : view->topRightToolBar()->actions())
    {
        if (action->text() == QStringLiteral("Collapse All"))
        {
            collapseAll = action;
        }
    }
    check(collapseAll != nullptr && collapseAll->shortcuts().contains(QKeySequence("C,A")) &&
              collapseAll->shortcutContext() == Qt::WidgetWithChildrenShortcut,
          QStringLiteral("Collapse All is scoped to the focused tree"));

    check(view->topRightToolBar() != nullptr, QStringLiteral("the view offers a top-right toolbar"));
    check(view->topRightToolBar() && view->topRightToolBar()->actions().size() >= 3,
          QStringLiteral("the toolbar carries expand/collapse/filter"));

    // The cursor lands in the leading comment of the member, which the range extension covers.
    const int mainPosition = editor.positionAt(2, 5);
    const int localCommentPosition = editor.positionAt(3, 1);
    const int localPosition = editor.positionAt(4, 5);

    SuOutlineEntry mainEntry;
    mainEntry.name = QStringLiteral("main");
    mainEntry.filterKey = functions.settingKey;
    mainEntry.position = mainPosition;
    mainEntry.rangeStart = 0;
    mainEntry.rangeEnd = editor.positionAt(4, 10);
    const QModelIndex mainIndex = source->addEntry(mainEntry);

    SuOutlineEntry localEntry;
    localEntry.name = QStringLiteral("local");
    localEntry.filterKey = functions.settingKey;
    localEntry.position = localPosition;
    localEntry.highlightEnd = localPosition + 5;
    localEntry.rangeStart = localCommentPosition;
    localEntry.rangeEnd = editor.positionAt(4, 10);
    source->addEntry(localEntry, mainIndex);

    follow(view, selectionPayload(path, 28, 28));
    QCoreApplication::processEvents();
    check(tree->model() == model, QStringLiteral("the view installs the editor's model"));
    check(tree->currentIndex().data().toString() == QStringLiteral("local"),
          QStringLiteral("the cursor in the member comment selects the member"));
    check(tree->isExpanded(tree->model()->index(0, 0)),
          QStringLiteral("the parent row is expanded after the model settles"));

    bool currentChangeSeenByTree = false;
    QObject::connect(tree->selectionModel(), &QItemSelectionModel::currentChanged, tree,
                     [&currentChangeSeenByTree](const QModelIndex&, const QModelIndex&)
    {
        currentChangeSeenByTree = true;
    });
    follow(view, selectionPayload(path, 4, 4));
    check(tree->currentIndex().data().toString() == QStringLiteral("main"),
          QStringLiteral("a cursor on the declaration selects the top-level symbol"));
    check(currentChangeSeenByTree,
          QStringLiteral("cursor following emits currentChanged so the tree repaints its current row"));

    follow(view, selectionPayload(path, 1000, 1000));
    check(!tree->currentIndex().isValid(),
          QStringLiteral("a cursor outside every symbol clears the outline selection"));

    follow(view, selectionPayload(path, 28, 28));
    const QModelIndex localIndex = tree->currentIndex();
    check(localIndex.isValid(), QStringLiteral("the member is selected again"));
    QMetaObject::invokeMethod(tree, "activated", Qt::DirectConnection, Q_ARG(QModelIndex, localIndex));
    check(viewer->textCursor().selectionStart() == localPosition,
          QStringLiteral("activating a row reveals the row's offset in the editor"));

    check(viewer->textCursor().selectionStart() == localPosition &&
              viewer->textCursor().selectionEnd() == localPosition + 5,
          QStringLiteral("activating a row selects the symbol's own range"));

    tree->selectionModel()->setCurrentIndex(mainIndex, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    check(viewer->textCursor().selectionStart() == mainPosition,
          QStringLiteral("changing the Outline current index reveals the new row in the editor"));
    tree->selectionModel()->setCurrentIndex(localIndex,
                                            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    check(viewer->textCursor().selectionStart() == localPosition &&
              viewer->textCursor().selectionEnd() == localPosition + 5,
          QStringLiteral("changing the Outline current index selects the symbol's own range"));

    // Switching the window selection away from the editor drops the editor's model.
    follow(view, QVariantMap {});
    check(tree->model() == emptyModel, QStringLiteral("an empty selection falls back to the empty model"));
    check(!tree->currentIndex().isValid(), QStringLiteral("the fallback clears the selection"));

    follow(view, selectionPayload(path, 28, 28));
    check(tree->model() == model, QStringLiteral("the editor's model is installed again"));

    // The editor owns the model; its destruction must not leave the view on a dead tree.
    delete model;
    QCoreApplication::processEvents();
    check(tree->model() == emptyModel, QStringLiteral("a destroyed model falls back to the empty model"));

    delete view;
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
