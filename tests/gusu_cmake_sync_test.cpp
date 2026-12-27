// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCmakeProjectSync: the automatic create/move/remove path against a temporary CMake project,
// the manageBuildFiles switch, the explicit addExistingFiles action and Problems reporting.
// No cmake process is needed.

#include "SuCmakeProjectSync.h"

#include "SuProject.h"
#include "SuProjectBuildFileSync.h"
#include "SuProblemManager.h"
#include "SuProblems.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>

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
    if (file.write(bytes) != bytes.size())
    {
        return false;
    }
    file.close();
    return true;
}

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

int problemsFor(const QString& projectName)
{
    return SuProblemManager::instance()->problemsForProject(projectName).size();
}

QString problemMessagesFor(const QString& projectName)
{
    QStringList messages;
    for (const SuProblem& problem : SuProblemManager::instance()->problemsForProject(projectName))
    {
        messages.append(problem.message);
    }
    return messages.join(QStringLiteral("; "));
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cmake-sync-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("the fixture directory is available"));

    const QString workspaceName = QStringLiteral("cmake-sync-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("the workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager opens the workspace: %1").arg(error));

    TestProjectCreator creator;
    const QString name = QStringLiteral("cmakedemo");
    SuProject* project = creator.create(name, QDir { temporary.path() }.filePath(name), &error);
    check(project != nullptr, QStringLiteral("the CMake project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    const QPair<bool, QString> added = SuProjectManager::instance()->add(project);
    check(added.first, QStringLiteral("the project is registered: %1").arg(added.second));
    if (!added.first)
    {
        return 1;
    }
    const QString root = project->location();
    const QString buildFile = QDir { root }.filePath(QStringLiteral("CMakeLists.txt"));

    check(writeFile(QDir { root }.filePath(QStringLiteral("main.cpp")), QByteArray { "int main() {}\n" }),
          QStringLiteral("the initial source is written"));
    const QByteArray buildText { "cmake_minimum_required(VERSION 3.20)\n"
                                 "project(demo LANGUAGES CXX)\n"
                                 "add_executable(demo main.cpp)\n" };
    check(writeFile(buildFile, buildText), QStringLiteral("the build file is written"));

    SuCmakeProjectSync sync;
    check(sync.isAvailableFor(QDir { root }.filePath(QStringLiteral("main.cpp"))),
          QStringLiteral("the service covers a file inside the project"));
    check(!sync.isAvailableFor(QStringLiteral("/somewhere/else/main.cpp")),
          QStringLiteral("the service ignores a path outside every project"));

    // --- Create ---------------------------------------------------------------------------
    const QString util = QDir { root }.filePath(QStringLiteral("util.cpp"));
    check(writeFile(util, QByteArray { "void util() {}\n" }), QStringLiteral("the new source is written"));
    sync.pathsCreated({ util });
    QString text = readFile(buildFile);
    check(text.contains(QStringLiteral("add_executable(demo main.cpp\n    util.cpp\n)")),
          QStringLiteral("creating a source adds it on its own line"));

    sync.pathsCreated({ util });
    check(readFile(buildFile) == text, QStringLiteral("creating the same file again changes nothing"));

    // --- Header ---------------------------------------------------------------------------
    const QString header = QDir { root }.filePath(QStringLiteral("util.h"));
    check(writeFile(header, QByteArray { "void util();\n" }), QStringLiteral("the header is written"));
    sync.pathsCreated({ header });
    check(readFile(buildFile).contains(QStringLiteral("util.h")),
          QStringLiteral("a header is listed next to its source"));

    // --- Rename and move ------------------------------------------------------------------
    const QString moved = QDir { root }.filePath(QStringLiteral("moved.cpp"));
    QFile::rename(util, moved);
    sync.pathsMoved(util, moved);
    text = readFile(buildFile);
    check(text.contains(QStringLiteral("moved.cpp")) && !text.contains(QStringLiteral("util.cpp")),
          QStringLiteral("renaming a source replaces its argument in place"));
    check(text.count(QStringLiteral("moved.cpp")) == 1, QStringLiteral("the rename does not duplicate the entry"));

    // --- Remove ---------------------------------------------------------------------------
    QFile::remove(moved);
    sync.pathsRemoved({ moved });
    text = readFile(buildFile);
    check(!text.contains(QStringLiteral("moved.cpp")), QStringLiteral("removing a source removes its argument"));
    check(problemsFor(name) == 0, QStringLiteral("a successful sync leaves no Problems record"));

    // --- Refuse to empty a target ---------------------------------------------------------
    check(writeFile(buildFile, buildText), QStringLiteral("the build file is reset"));
    QFile::remove(QDir { root }.filePath(QStringLiteral("main.cpp")));
    sync.pathsRemoved({ QDir { root }.filePath(QStringLiteral("main.cpp")) });
    check(readFile(buildFile) == QString::fromUtf8(buildText),
          QStringLiteral("removing the last source leaves the build file unchanged"));
    check(problemsFor(name) > 0, QStringLiteral("the refusal is reported through Problems"));
    const QList<SuProblem> refusalProblems = SuProblemManager::instance()->problemsForProject(name);
    check(!refusalProblems.isEmpty() && refusalProblems.first().message.contains(QStringLiteral("last source")),
          QStringLiteral("the Problems message explains why"));

    // A later successful edit clears the record.
    check(writeFile(QDir { root }.filePath(QStringLiteral("main.cpp")), QByteArray { "int main() {}\n" }),
          QStringLiteral("the source is restored"));
    const QString fresh = QDir { root }.filePath(QStringLiteral("fresh.cpp"));
    check(writeFile(fresh, QByteArray { "void fresh() {}\n" }), QStringLiteral("a fresh source is written"));
    sync.pathsCreated({ fresh });
    check(problemsFor(name) == 0, QStringLiteral("a successful sync clears the project's Problems"));

    // --- More than one target is refused --------------------------------------------------
    const QByteArray twoTargets { "cmake_minimum_required(VERSION 3.20)\n"
                                  "add_executable(one one.cpp)\n"
                                  "add_library(two two.cpp)\n" };
    check(writeFile(buildFile, twoTargets), QStringLiteral("the two-target build file is written"));
    const QString extra = QDir { root }.filePath(QStringLiteral("extra.cpp"));
    check(writeFile(extra, QByteArray { "void extra() {}\n" }), QStringLiteral("the extra source is written"));
    sync.pathsCreated({ extra });
    check(readFile(buildFile) == QString::fromUtf8(twoTargets),
          QStringLiteral("a file with two targets is not modified"));
    check(problemsFor(name) > 0, QStringLiteral("the ambiguity is reported through Problems"));

    // --- The per-project switch (Project view action, GusuProject.ini) ---------------------
    check(writeFile(buildFile, buildText), QStringLiteral("the build file is reset again"));
    check(sync.isManaging(root), QStringLiteral("management is on by default"));
    check(!sync.setManaging(QStringLiteral("/somewhere/else/main.cpp"), false),
          QStringLiteral("a path outside every project cannot store the switch"));
    check(sync.setManaging(root, false), QStringLiteral("the project turns automatic management off"));
    check(!sync.isManaging(root), QStringLiteral("the project reports management as off"));
    check(!project->settingValue(QStringLiteral("build/cmake/manageBuildFiles"), true).toBool(),
          QStringLiteral("the switch is stored in the project settings (GusuProject.ini)"));
    SuProblemManager::instance()->clearProject(name);
    const QString ignored = QDir { root }.filePath(QStringLiteral("ignored.cpp"));
    check(writeFile(ignored, QByteArray { "void ignored() {}\n" }), QStringLiteral("the ignored source is written"));
    sync.pathsCreated({ ignored });
    check(readFile(buildFile) == QString::fromUtf8(buildText),
          QStringLiteral("automatic synchronization does nothing while the switch is off"));
    check(problemsFor(name) == 0, QStringLiteral("the switch also silences the reports"));

    // The explicit action still answers the user while the switch is off.
    const SuProjectBuildFileSyncResult manual = sync.addExistingFiles({ ignored });
    check(manual.added == QStringList { ignored },
          QStringLiteral("Add Existing Files still edits while automatic management is off"));
    check(readFile(buildFile).contains(QStringLiteral("ignored.cpp")),
          QStringLiteral("the manual request added the file"));

    const SuProjectBuildFileSyncResult duplicate = sync.addExistingFiles({ ignored });
    check(duplicate.added.isEmpty() && !duplicate.messages.isEmpty(),
          QStringLiteral("an already listed file is reported as skipped, not added again"));

    check(sync.setManaging(root, true), QStringLiteral("the project turns automatic management back on"));
    check(sync.isManaging(root), QStringLiteral("the project reports management as on again"));

    // --- add_subdirectory on a directory move ---------------------------------------------
    const QByteArray subBuild { "cmake_minimum_required(VERSION 3.20)\n"
                                "add_subdirectory(sub)\n"
                                "add_executable(demo main.cpp)\n" };
    check(writeFile(buildFile, subBuild), QStringLiteral("the build file with add_subdirectory is written"));
    const QString sub = QDir { root }.filePath(QStringLiteral("sub"));
    check(QDir { root }.mkpath(QStringLiteral("sub")), QStringLiteral("the subdirectory is created"));
    check(writeFile(QDir { sub }.filePath(QStringLiteral("CMakeLists.txt")),
                    QByteArray { "add_library(sub_lib sub.cpp)\n" }),
          QStringLiteral("the subdirectory build file is written"));
    check(writeFile(QDir { sub }.filePath(QStringLiteral("sub.cpp")), QByteArray { "int sub();\n" }),
          QStringLiteral("the subdirectory source is written"));
    const QString subMoved = QDir { root }.filePath(QStringLiteral("sources"));
    check(QDir { root }.rename(QStringLiteral("sub"), QStringLiteral("sources")),
          QStringLiteral("the subdirectory is renamed"));
    sync.pathsMoved(sub, subMoved);
    text = readFile(buildFile);
    check(text.contains(QStringLiteral("add_subdirectory(sources)")) &&
              !text.contains(QStringLiteral("add_subdirectory(sub)")),
          QStringLiteral("a directory rename updates the parent's add_subdirectory"));

    // --- Moving a directory inside the same build file --------------------------------------
    // The gusu tree layout: core/CMakeLists.txt lists core/build/*.cpp, and core/build is moved
    // under core/project. The nearest build file does not change, but the relative path does.
    const QByteArray coreBuild { "cmake_minimum_required(VERSION 3.20)\n"
                                 "set(TARGET core)\n"
                                 "add_library(${TARGET} SHARED)\n"
                                 "target_sources(${TARGET} PRIVATE\n"
                                 "    build/SuBuildService.cpp\n"
                                 "    build/SuBuildGate.cpp\n"
                                 ")\n"
                                 "target_sources(${TARGET}\n"
                                 "    PUBLIC\n"
                                 "    FILE_SET headers_build TYPE HEADERS\n"
                                 "        BASE_DIRS build\n"
                                 "        FILES\n"
                                 "            build/SuBuildGate.h\n"
                                 ")\n" };
    const QString coreDir = QDir { root }.filePath(QStringLiteral("core"));
    const QString coreFile = QDir { coreDir }.filePath(QStringLiteral("CMakeLists.txt"));
    check(QDir { root }.mkpath(QStringLiteral("core/build")), QStringLiteral("the core/build directory is created"));
    check(writeFile(coreFile, coreBuild), QStringLiteral("the core build file is written"));
    for (const QString& name :
         { QStringLiteral("SuBuildService.cpp"), QStringLiteral("SuBuildGate.cpp"), QStringLiteral("SuBuildGate.h") })
    {
        check(writeFile(QDir { coreDir }.filePath(QStringLiteral("build/") + name), QByteArray { "// fixture\n" }),
              QStringLiteral("the core source is written"));
    }
    const QString oldBuildDir = QDir { coreDir }.filePath(QStringLiteral("build"));
    const QString newBuildDir = QDir { coreDir }.filePath(QStringLiteral("project/build"));
    check(QDir { root }.mkpath(QStringLiteral("core/project")), QStringLiteral("core/project is created"));
    check(QDir { root }.rename(QStringLiteral("core/build"), QStringLiteral("core/project/build")),
          QStringLiteral("core/build is moved under core/project"));
    sync.pathsMoved(oldBuildDir, newBuildDir);
    const QString coreText = readFile(coreFile);
    check(coreText.contains(QStringLiteral("    project/build/SuBuildService.cpp\n")) &&
              coreText.contains(QStringLiteral("    project/build/SuBuildGate.cpp\n")) &&
              !coreText.contains(QStringLiteral("    build/")),
          QStringLiteral("moving a directory inside one build file renames its source entries"));
    check(coreText.contains(QStringLiteral("BASE_DIRS project/build")) &&
              coreText.contains(QStringLiteral("            project/build/SuBuildGate.h\n")),
          QStringLiteral("the moved directory's FILE_SET base directory and header follow"));
    check(problemsFor(name) == 0, QStringLiteral("the intra-file directory move reports no Problems"));

    // --- Removing a directory: the file list is captured before deletion -------------------
    const QByteArray directoryBuild { "cmake_minimum_required(VERSION 3.20)\n"
                                      "add_executable(demo main.cpp extra/helper.cpp)\n" };
    check(writeFile(buildFile, directoryBuild), QStringLiteral("the build file lists a subdirectory source"));
    const QString extraDir = QDir { root }.filePath(QStringLiteral("extra"));
    check(QDir { root }.mkpath(QStringLiteral("extra")), QStringLiteral("the extra directory is created"));
    check(writeFile(QDir { extraDir }.filePath(QStringLiteral("helper.cpp")), QByteArray { "void helper() {}\n" }),
          QStringLiteral("the subdirectory source is written"));
    check(writeFile(QDir { extraDir }.filePath(QStringLiteral("other.cpp")), QByteArray { "void other() {}\n" }),
          QStringLiteral("the unlisted subdirectory source is written"));
    QDir { extraDir }.removeRecursively();
    sync.pathsRemoved({ QDir { extraDir }.filePath(QStringLiteral("helper.cpp")),
                        QDir { extraDir }.filePath(QStringLiteral("other.cpp")) });
    text = readFile(buildFile);
    check(text.contains(QStringLiteral("add_executable(demo main.cpp)")) &&
              !text.contains(QStringLiteral("extra/helper.cpp")),
          QStringLiteral("a removed directory's listed file is removed from the target"));

    // --- Qt wrapper commands: the app's own qt_add_executable is editable ----------------
    const QByteArray qtBuild { "cmake_minimum_required(VERSION 3.20)\n"
                               "project(demo LANGUAGES CXX)\n"
                               "qt_add_executable(demo main.cpp)\n" };
    check(writeFile(buildFile, qtBuild), QStringLiteral("the qt_add_executable build file is written"));
    const QString qtSource = QDir { root }.filePath(QStringLiteral("qtadded.cpp"));
    check(writeFile(qtSource, QByteArray { "void qtadded() {}\n" }), QStringLiteral("the Qt source is written"));
    sync.pathsCreated({ qtSource });
    check(readFile(buildFile).contains(QStringLiteral("qt_add_executable(demo main.cpp\n    qtadded.cpp\n)")),
          QStringLiteral("a source is added to a qt_add_executable target"));
    const QString qtRenamed = QDir { root }.filePath(QStringLiteral("qtrenamed.cpp"));
    QFile::rename(qtSource, qtRenamed);
    sync.pathsMoved(qtSource, qtRenamed);
    text = readFile(buildFile);
    check(text.contains(QStringLiteral("qtrenamed.cpp")) && !text.contains(QStringLiteral("qtadded.cpp")),
          QStringLiteral("a rename inside qt_add_executable replaces the argument"));
    QFile::remove(qtRenamed);
    sync.pathsRemoved({ qtRenamed });
    check(!readFile(buildFile).contains(QStringLiteral("qtrenamed.cpp")),
          QStringLiteral("a remove inside qt_add_executable drops the argument"));
    check(problemsFor(name) == 0, QStringLiteral("the Qt wrapper edits report no Problems"));

    // --- Adding files keeps the directory block and the matching header file set -----------
    const QString layoutDir = QDir { root }.filePath(QStringLiteral("layout"));
    check(QDir { root }.mkpath(QStringLiteral("layout/common")),
          QStringLiteral("the layout fixture directory is created"));
    const QByteArray layoutBuild { "cmake_minimum_required(VERSION 3.20)\n"
                                   "project(layout LANGUAGES CXX)\n"
                                   "add_library(layout SHARED)\n"
                                   "target_sources(layout PRIVATE\n"
                                   "    build/Build.cpp\n"
                                   "    build/Gate.cpp\n"
                                   "\n"
                                   "    common/Model.cpp\n"
                                   "    common/Utils.cpp\n"
                                   "\n"
                                   "    workbench/Window.cpp\n"
                                   ")\n"
                                   "target_sources(layout\n"
                                   "    PUBLIC\n"
                                   "    FILE_SET headers_build TYPE HEADERS\n"
                                   "        BASE_DIRS build\n"
                                   "        FILES\n"
                                   "            build/Build.h\n"
                                   "            build/Gate.h\n"
                                   "    FILE_SET headers_common TYPE HEADERS\n"
                                   "        BASE_DIRS common\n"
                                   "        FILES\n"
                                   "            common/Model.h\n"
                                   "            common/Utils.h\n"
                                   ")\n" };
    const QString layoutFile = QDir { layoutDir }.filePath(QStringLiteral("CMakeLists.txt"));
    check(writeFile(layoutFile, layoutBuild), QStringLiteral("the layout build file is written"));
    const QString layoutSource = QDir { layoutDir }.filePath(QStringLiteral("common/SuAppLauncher.cpp"));
    const QString layoutHeader = QDir { layoutDir }.filePath(QStringLiteral("common/SuAppLauncher.h"));
    check(writeFile(layoutSource, QByteArray { "void launch() {}\n" }) &&
              writeFile(layoutHeader, QByteArray { "void launch();\n" }),
          QStringLiteral("the layout source and header are written"));
    sync.pathsCreated({ layoutSource, layoutHeader });
    const QString layoutText = readFile(layoutFile);
    check(layoutText.contains(QStringLiteral("    common/Model.cpp\n"
                                             "    common/Utils.cpp\n"
                                             "    common/SuAppLauncher.cpp\n"
                                             "\n"
                                             "    workbench/Window.cpp\n")),
          QStringLiteral("an added source stays in its directory block"));
    const bool headerPlaced = layoutText.contains(QStringLiteral("            common/Model.h\n"
                                                                 "            common/Utils.h\n"
                                                                 "            common/SuAppLauncher.h\n"
                                                                 ")\n"));
    if (!headerPlaced)
    {
        QTextStream { stderr } << "layout CMakeLists.txt after the edit:\n" << layoutText << '\n';
    }
    check(headerPlaced, QStringLiteral("an added header goes to the matching FILE_SET"));
    const QString layoutProblems = problemMessagesFor(name);
    check(layoutProblems.isEmpty(), QStringLiteral("the layout edits report no Problems: %1").arg(layoutProblems));

    return failures == 0 ? 0 : 1;
}
