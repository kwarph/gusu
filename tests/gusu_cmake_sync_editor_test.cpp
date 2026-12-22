// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The synchronizer against an OPEN build file: the model parses the buffer, the edit goes
// through SuEditor::applyTextEdits() (one undo step) and the disk keeps the old text until the
// user saves.

#include "SuCmakeProjectSync.h"

#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectBuildFileSync.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTextBlock>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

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
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

QString readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString {};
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cmake-sync-editor-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscmakeeditor.so")),
          QStringLiteral("the CMake plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start: %1").arg(error));
    auto* editorService = SuServices::get<SuEditorService>();
    auto* sync = SuServices::get<SuProjectBuildFileSync>();
    check(editorService != nullptr, QStringLiteral("the editor service is registered"));
    check(sync != nullptr, QStringLiteral("the CMake build-file sync service is registered"));
    if (!editorService || !sync)
    {
        return 1;
    }

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("the fixture directory is available"));
    const QString workspaceName = QStringLiteral("cmake-sync-editor-%1").arg(QCoreApplication::applicationPid());
    check(SuWorkspacePaths::ensure(workspaceName, &error) &&
              SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the workspace opens: %1").arg(error));

    TestProjectCreator creator;
    SuProject* project =
        creator.create(QStringLiteral("test1"), QDir { temporary.path() }.filePath(QStringLiteral("test1")), &error);
    check(project != nullptr && SuProjectManager::instance()->add(project).first,
          QStringLiteral("the project is created and registered: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    const QString root = project->location();
    const QString buildFile = QDir { root }.filePath(QStringLiteral("CMakeLists.txt"));
    const QByteArray buildText { "cmake_minimum_required(VERSION 3.20)\n"
                                 "project(test1 LANGUAGES CXX)\n"
                                 "add_executable(test1\n"
                                 "    main.cpp\n"
                                 ")\n" };
    check(writeFile(QDir { root }.filePath(QStringLiteral("main.cpp")), QByteArray { "int main() {}\n" }) &&
              writeFile(buildFile, buildText),
          QStringLiteral("the project fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("cmake-sync-editor-test"));
    window.setupUi();
    check(editorService->openFile(&window, buildFile) != nullptr, QStringLiteral("the build file opens"));
    auto* editor = qobject_cast<SuTextEditor*>(editorService->editorForFile(buildFile));
    check(editor != nullptr, QStringLiteral("the editor is a text editor"));
    if (!editor)
    {
        return 1;
    }

    // Two class files, as File > New creates them: the source first, then the header.
    const QStringList class1 { QDir { root }.filePath(QStringLiteral("MyClass.cpp")),
                               QDir { root }.filePath(QStringLiteral("MyClass.h")) };
    const QStringList class2 { QDir { root }.filePath(QStringLiteral("MyClass2.cpp")),
                               QDir { root }.filePath(QStringLiteral("MyClass2.h")) };
    for (const QString& path : class1 + class2)
    {
        check(writeFile(path, QByteArray { "// fixture\n" }), QStringLiteral("the class file is written"));
        sync->pathsCreated({ path });
    }
    const QString afterCreate = editor->text();
    check(afterCreate.contains(QStringLiteral("MyClass2.h")) &&
              afterCreate.indexOf(QStringLiteral("MyClass.cpp")) < afterCreate.indexOf(QStringLiteral("MyClass2.cpp")),
          QStringLiteral("both class files are listed in the open buffer"));
    check(readFile(buildFile) == QString::fromUtf8(buildText),
          QStringLiteral("the disk file is untouched until the user saves"));

    // The reported flow: select MyClass2.cpp and MyClass2.h, delete both.
    for (const QString& path : class2)
    {
        QFile::remove(path);
    }
    sync->pathsRemoved(class2);

    const QString afterDelete = editor->text();
    QTextStream { stdout } << "--- buffer after deleting both files ---\n" << afterDelete << "\n";
    check(afterDelete == QStringLiteral("cmake_minimum_required(VERSION 3.20)\n"
                                        "project(test1 LANGUAGES CXX)\n"
                                        "add_executable(test1\n"
                                        "    main.cpp\n"
                                        "    MyClass.cpp\n"
                                        "    MyClass.h\n"
                                        ")\n"),
          QStringLiteral("deleting two files removes exactly their two arguments"));

    // Saving writes the cleaned list, and the next read sees the same file.
    check(editor->saveDocument(&error), QStringLiteral("the buffer saves: %1").arg(error));
    check(readFile(buildFile) == afterDelete, QStringLiteral("the saved file matches the buffer"));

    // --- The reported layout: several arguments on one line -----------------------------
    // Deleting two adjacent inline arguments must not glue the survivors together
    // (MyClass.cpp MyClass.h MyClass2.cpp MyClass2.h) -> (MyClass.cpp MyClass.h)).
    const QByteArray mixedLayout { "add_executable(test1\n"
                                   "    main.cpp\n"
                                   "    MyClass.cpp MyClass.h MyClass2.cpp MyClass2.h)\n" };
    const QString expected { QStringLiteral("add_executable(test1\n"
                                            "    main.cpp\n"
                                            "    MyClass.cpp MyClass.h)\n") };
    const QList<QStringList> orders { { class2.at(0), class2.at(1) }, { class2.at(1), class2.at(0) } };
    int scenario = 0;
    for (const QStringList& order : orders)
    {
        ++scenario;
        check(writeFile(buildFile, mixedLayout), QStringLiteral("scenario %1: the layout is written").arg(scenario));
        check(editor->reloadDocument(&error),
              QStringLiteral("scenario %1: the editor reloads: %2").arg(scenario).arg(error));
        for (const QString& path : class2)
        {
            check(writeFile(path, QByteArray { "// fixture\n" }), QStringLiteral("scenario %1: fixture").arg(scenario));
        }
        sync->pathsRemoved(order);
        check(editor->text() == expected,
              QStringLiteral("scenario %1: deleting two inline arguments keeps the survivors apart").arg(scenario));
        check(readFile(buildFile) == QString::fromUtf8(mixedLayout),
              QStringLiteral("scenario %1: the disk keeps the old text until the user saves").arg(scenario));
        check(editor->saveDocument(&error), QStringLiteral("scenario %1: the buffer saves").arg(scenario));
        check(readFile(buildFile) == expected, QStringLiteral("scenario %1: the saved file is correct").arg(scenario));
    }

    return failures == 0 ? 0 : 1;
}
