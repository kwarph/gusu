// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Project view "Link with Editor": the current-editor activation topic selects the file,
// expands the lazy ancestors and centers its row; the toggle stops and resumes the link.

#include "SuConsole.h"
#include "SuProjectManager.h"
#include "SuProjectModel.h"
#include "SuProjectProxyModel.h"
#include "SuProjectView.h"
#include "SuProjectFilters.h"
#include "SuSelectionKeys.h"
#include "SuTextEditor.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeView>
#include <QVariantMap>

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

void writeFile(const QString& path)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (file.open(QIODevice::WriteOnly))
    {
        file.write("// fixture\n");
    }
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-link-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    QSettings settings;
    settings.remove(QStringLiteral("gusu/projectView"));
    settings.sync();

    const QString workspaceName = QStringLiteral("link-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));

    TestProjectCreator creator;
    SuProject* project = creator.create(QStringLiteral("link-project"),
                                        QDir { temporary.path() }.filePath(QStringLiteral("link-project")), &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    const auto [added, addError] = SuProjectManager::instance()->add(project);
    check(added, QStringLiteral("project is added: %1").arg(addError));

    const QString rootPath = project->location();
    const auto pathFor = [&rootPath](const QString& relative)
    {
        return QDir { rootPath }.filePath(relative);
    };

    const QString targetPath = pathFor(QStringLiteral("src/deep/mTarget.cpp"));
    const QString otherPath = pathFor(QStringLiteral("src/other.cpp"));
    const QString secretPath = pathFor(QStringLiteral("src/secret.cpp"));
    const QString hiddenPath = pathFor(QStringLiteral("build/hidden.cpp"));
    writeFile(pathFor(QStringLiteral("main.cpp")));
    writeFile(otherPath);
    writeFile(secretPath);
    writeFile(hiddenPath);
    for (int index = 0; index < 16; ++index)
    {
        writeFile(pathFor(QStringLiteral("src/deep/a%1.cpp").arg(index, 2, 10, QLatin1Char('0'))));
        writeFile(pathFor(QStringLiteral("src/deep/z%1.cpp").arg(index, 2, 10, QLatin1Char('0'))));
    }
    writeFile(targetPath);

    SuProjectModel model;
    SuProjectFilterState filterState;
    QHash<QString, bool> filters = filterState.enabledItems();
    filters.insert(QStringLiteral("buildOutput"), true);
    filterState.apply(filters, {});
    SuProjectProxyModel proxy { &filterState, nullptr };
    SuProjectView view;
    check(view.setupUi(&model, &proxy, false, true, true),
          QStringLiteral("the project view is set up with the shared model and its proxy"));

    // F2 also renames the symbol under the editor caret. A window-scoped tree action would be
    // enabled window-wide whenever the tree has a selection, so both F2 actions would match and
    // Qt would drop the ambiguous shortcut; the tree action is scoped to its own widget.
    QAction* treeRename = nullptr;
    if (view.internalView())
    {
        for (QAction* action : view.internalView()->actions())
        {
            if (action->shortcut() == QKeySequence(QStringLiteral("F2")))
            {
                treeRename = action;
                break;
            }
        }
    }
    check(treeRename && treeRename->shortcutContext() == Qt::WidgetWithChildrenShortcut,
          QStringLiteral("the project tree rename shortcut is scoped to the focused tree"));

    TestWindow window;
    window.setId(QStringLiteral("project-link-test"));
    window.setupUi();
    window.resize(900, 700);
    window.show();

    QcwTabFolder* folder = window.sharedFolder();
    check(folder != nullptr, QStringLiteral("the window has a shared folder"));
    if (!folder)
    {
        return 1;
    }
    folder->addTab(&view, QStringLiteral("Projects"), QIcon {});
    folder->setCurrentIndex(folder->indexOf(&view));
    QCoreApplication::processEvents();

    QcwTopicService* topics = window.topicService();
    check(topics != nullptr, QStringLiteral("the window has a topic service"));
    if (!topics)
    {
        return 1;
    }

    const auto publishCurrentEditor = [topics](const QString& path)
    {
        QVariantMap payload;
        payload.insert(QString(SuSelectionKeys::Path), path);
        topics->publish(QString(SuSelectionKeys::CurrentEditorTopic), payload);
    };

    publishCurrentEditor(targetPath);
    QCoreApplication::processEvents();

    check(model.indexForPath(targetPath).isValid(), QStringLiteral("the link loads the lazy ancestors"));
    auto* viewProxy = qobject_cast<QSortFilterProxyModel*>(view.internalView()->model());
    check(viewProxy != nullptr, QStringLiteral("the view shows a proxy model"));
    if (!viewProxy)
    {
        return 1;
    }

    const QModelIndex targetSource = model.indexForPath(targetPath);
    const QModelIndex targetProxy = viewProxy->mapFromSource(targetSource);
    check(targetProxy.isValid(), QStringLiteral("the linked file has a proxy row"));
    check(view.selectedPaths() == QStringList { targetPath }, QStringLiteral("the link selects the linked file"));
    check(view.internalView()->currentIndex() == targetProxy,
          QStringLiteral("the linked file becomes the current row"));

    const QModelIndex srcSource = model.indexForPath(pathFor(QStringLiteral("src")));
    const QModelIndex deepSource = model.indexForPath(pathFor(QStringLiteral("src/deep")));
    check(srcSource.isValid() && deepSource.isValid(), QStringLiteral("the source ancestors are loaded"));
    check(view.internalView()->isExpanded(viewProxy->mapFromSource(srcSource)) &&
              view.internalView()->isExpanded(viewProxy->mapFromSource(deepSource)),
          QStringLiteral("the link expands the ancestors"));

    const QRect targetRect = view.internalView()->visualRect(targetProxy);
    const int viewportHeight = view.internalView()->viewport()->height();
    check(targetRect.isValid() && viewportHeight > 0, QStringLiteral("the linked row is visible"));
    check(viewportHeight > 0 && qAbs(targetRect.center().y() - viewportHeight / 2) < 100,
          QStringLiteral("the linked row is scrolled towards the vertical center"));

    // End to end: a real editor becoming current publishes the activation topic, not only the
    // hand-built payload of the checks above.
    auto* editor = new SuTextEditor;
    folder->addTab(editor, QStringLiteral("mTarget.cpp"), QIcon {});
    folder->setCurrentIndex(folder->indexOf(editor));
    QCoreApplication::processEvents();
    editor->openPath(otherPath);
    QCoreApplication::processEvents();
    check(window.currentView() == editor, QStringLiteral("the editor is the current view"));
    check(view.selectedPaths() == QStringList { otherPath },
          QStringLiteral("a real editor activation links the Project view"));

    // Hidden resources stay hidden: neither a hidden folder nor a file matching a filter may
    // pull the tree away from its current selection.
    filterState.apply(filterState.enabledItems(), { QStringLiteral("secret.cpp") });
    publishCurrentEditor(secretPath);
    QCoreApplication::processEvents();
    check(view.selectedPaths() == QStringList { otherPath },
          QStringLiteral("a file hidden by its own pattern is not linked"));

    filterState.apply(filterState.enabledItems(), {});
    publishCurrentEditor(hiddenPath);
    QCoreApplication::processEvents();
    check(view.selectedPaths() == QStringList { otherPath },
          QStringLiteral("a file below a hidden directory is not linked"));

    QAction* linkAction = nullptr;
    for (QAction* action : view.findChildren<QAction*>())
    {
        if (action->text() == QStringLiteral("Link with Editor"))
        {
            linkAction = action;
            break;
        }
    }
    check(linkAction != nullptr && linkAction->isCheckable() && linkAction->isChecked(),
          QStringLiteral("Link with Editor is a checked toggle by default"));
    if (!linkAction)
    {
        return 1;
    }

    linkAction->trigger();
    check(!linkAction->isChecked(), QStringLiteral("the toggle can be switched off"));
    publishCurrentEditor(targetPath);
    QCoreApplication::processEvents();
    check(view.selectedPaths() == QStringList { otherPath },
          QStringLiteral("a switched-off link ignores the next activation"));

    linkAction->trigger();
    check(linkAction->isChecked(), QStringLiteral("the toggle can be switched on again"));
    check(view.selectedPaths() == QStringList { targetPath },
          QStringLiteral("switching the link on follows the current editor immediately"));

    publishCurrentEditor(QDir { temporary.path() }.filePath(QStringLiteral("outside.cpp")));
    QCoreApplication::processEvents();
    check(view.selectedPaths() == QStringList { targetPath },
          QStringLiteral("a path outside every project leaves the selection alone"));

    // The link must also work while another view of the window is current.
    // A view needs its UI built before it can act as a tab page; the console constructor only
    // allocates the state now.
    SuConsole console;
    console.setupUi();
    folder->addTab(&console, QStringLiteral("Console"), QIcon {});
    folder->setCurrentIndex(folder->indexOf(&console));
    QCoreApplication::processEvents();
    check(window.currentView() == &console, QStringLiteral("the console becomes the current view"));
    publishCurrentEditor(otherPath);
    QCoreApplication::processEvents();
    check(view.selectedPaths() == QStringList { otherPath },
          QStringLiteral("the link follows the editor while the Project view is not current"));

    // File > New asks the view where a new file belongs: the selected folder, the parent of the
    // selected file, or the project root. This is what makes a right click on `src/deep` create
    // the file there instead of at the project root.
    const auto targetForPath = [&](const QString& path)
    {
        const QModelIndex source = model.indexForPath(path);
        if (!source.isValid() || !view.internalView() || !viewProxy)
        {
            return QStringLiteral("<invalid>");
        }
        view.internalView()->selectionModel()->setCurrentIndex(
            viewProxy->mapFromSource(source), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        return view.targetDirectory();
    };

    check(targetForPath(rootPath) == rootPath, QStringLiteral("the project node targets the project root"));
    check(targetForPath(pathFor(QStringLiteral("src"))) == pathFor(QStringLiteral("src")),
          QStringLiteral("a selected folder targets itself"));
    check(targetForPath(targetPath) == pathFor(QStringLiteral("src/deep")),
          QStringLiteral("a selected file targets its own directory"));

    if (view.internalView())
    {
        view.internalView()->selectionModel()->clear();
        check(view.targetDirectory().isEmpty(), QStringLiteral("no selection targets no directory"));
    }

    folder->removeTab(folder->indexOf(editor));
    delete editor;

    settings.remove(QStringLiteral("gusu/projectView"));
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
