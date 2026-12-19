// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuClangdRootDiscovery: project-bounded, nearest-first root discovery without a process.

#include "SuClangdRootDiscovery.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

bool writeFile(const QString& path, const QByteArray& contents = QByteArrayLiteral("x"))
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(contents) == contents.size();
}

QString join(const QString& base, const QString& relative)
{
    return QDir { base }.filePath(relative);
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString repo = join(temporary.path(), QStringLiteral("repo"));
    const QString project = join(repo, QStringLiteral("project"));
    const QString source = join(project, QStringLiteral("src/a.cpp"));
    check(writeFile(source), QStringLiteral("the source fixture is written"));
    check(writeFile(join(project, QStringLiteral("CMakeLists.txt")), QByteArrayLiteral("project(project)\n")),
          QStringLiteral("CMakeLists is written"));
    check(writeFile(join(project, QStringLiteral("build/compile_commands.json"))),
          QStringLiteral("the build compile database is written"));

    const QList<SuClangdProjectRoot> projectList { { QStringLiteral("project"), project } };

    SuClangdRoot root = SuClangdRootDiscovery::discover(source, projectList);
    check(root.root == project, QStringLiteral("the project root is found"));
    check(root.compileCommandsDir == join(project, QStringLiteral("build")),
          QStringLiteral("the build directory is reported separately"));
    check(root.projectName == QStringLiteral("project"), QStringLiteral("the project name is attached"));

    // A source subdirectory's CMakeLists is not a project root: the compile database at the
    // real project root must still win.
    check(writeFile(join(project, QStringLiteral("src/CMakeLists.txt")), QByteArrayLiteral("set(TARGET x)\n")),
          QStringLiteral("the source subdirectory CMakeLists is written"));
    root = SuClangdRootDiscovery::discover(source, projectList);
    check(root.root == project && root.compileCommandsDir == join(project, QStringLiteral("build")),
          QStringLiteral("a non-project CMakeLists does not hide the compile database"));

    check(writeFile(join(project, QStringLiteral("src/compile_commands.json"))),
          QStringLiteral("the nearer compile database is written"));
    root = SuClangdRootDiscovery::discover(source, projectList);
    check(root.root == join(project, QStringLiteral("src")), QStringLiteral("a nearer compile database wins"));
    check(root.compileCommandsDir == join(project, QStringLiteral("src")),
          QStringLiteral("its directory is the compile directory"));

    QTemporaryDir clangdDirectory;
    const QString clangdProject = join(clangdDirectory.path(), QStringLiteral("project"));
    const QString clangdSource = join(clangdProject, QStringLiteral("src/a.cpp"));
    check(writeFile(clangdSource), QStringLiteral("the .clangd source fixture is written"));
    check(writeFile(join(clangdProject, QStringLiteral(".clangd"))), QStringLiteral(".clangd is written"));
    root = SuClangdRootDiscovery::discover(clangdSource, { { QStringLiteral("clangd"), clangdProject } });
    check(root.root == clangdProject, QStringLiteral(".clangd defines the root"));

    QTemporaryDir flagsDirectory;
    const QString flagsProject = join(flagsDirectory.path(), QStringLiteral("project"));
    const QString flagsSource = join(flagsProject, QStringLiteral("src/a.cpp"));
    check(writeFile(flagsSource), QStringLiteral("the compile_flags source fixture is written"));
    check(writeFile(join(flagsProject, QStringLiteral("src/compile_flags.txt"))),
          QStringLiteral("compile_flags.txt is written"));
    root = SuClangdRootDiscovery::discover(flagsSource, { { QStringLiteral("flags"), flagsProject } });
    check(root.root == join(flagsProject, QStringLiteral("src")), QStringLiteral("compile_flags.txt defines the root"));

    QTemporaryDir boundaryDirectory;
    const QString boundaryProject = join(boundaryDirectory.path(), QStringLiteral("project"));
    const QString boundarySource = join(boundaryProject, QStringLiteral("src/a.cpp"));
    check(writeFile(boundarySource), QStringLiteral("the boundary source fixture is written"));
    check(writeFile(join(boundaryDirectory.path(), QStringLiteral("compile_commands.json"))),
          QStringLiteral("an ancestor compile database is written"));
    check(writeFile(join(boundaryProject, QStringLiteral("CMakeLists.txt")), QByteArrayLiteral("project(boundary)\n")),
          QStringLiteral("the project CMakeLists is written"));
    root = SuClangdRootDiscovery::discover(boundarySource, { { QStringLiteral("boundary"), boundaryProject } });
    check(root.root == boundaryProject, QStringLiteral("discovery does not cross above the containing project"));

    QTemporaryDir fallbackDirectory;
    const QString fallbackSource = join(fallbackDirectory.path(), QStringLiteral("a.cpp"));
    check(writeFile(fallbackSource), QStringLiteral("the fallback fixture is written"));
    root = SuClangdRootDiscovery::discover(fallbackSource, {});
    check(root.root == fallbackDirectory.path(), QStringLiteral("without a project the file directory is the root"));

    QTemporaryDir bareProjectDirectory;
    const QString bareProject = join(bareProjectDirectory.path(), QStringLiteral("bare"));
    const QString bareSource = join(bareProject, QStringLiteral("src/a.cpp"));
    check(writeFile(bareSource), QStringLiteral("the bare project fixture is written"));
    root = SuClangdRootDiscovery::discover(bareSource, { { QStringLiteral("bare"), bareProject } });
    check(root.root == bareProject, QStringLiteral("a project without markers falls back to its root"));

    QTemporaryDir nestedDirectory;
    const QString outer = join(nestedDirectory.path(), QStringLiteral("outer"));
    const QString inner = join(outer, QStringLiteral("inner"));
    const QString nestedSource = join(inner, QStringLiteral("a.cpp"));
    check(writeFile(nestedSource), QStringLiteral("the nested project fixture is written"));
    check(writeFile(join(inner, QStringLiteral("CMakeLists.txt")), QByteArrayLiteral("project(inner)\n")),
          QStringLiteral("the inner CMakeLists is written"));
    root = SuClangdRootDiscovery::discover(nestedSource,
                                           { { QStringLiteral("outer"), outer }, { QStringLiteral("inner"), inner } });
    check(root.root == inner && root.projectName == QStringLiteral("inner"),
          QStringLiteral("the longest containing project wins"));

    // The build service supplies the configured build directory (for example build/debug),
    // which root discovery does not walk into on its own.
    QTemporaryDir configuredDirectory;
    const QString configuredProject = join(configuredDirectory.path(), QStringLiteral("configured"));
    const QString configuredSource = join(configuredProject, QStringLiteral("src/a.cpp"));
    check(writeFile(configuredSource), QStringLiteral("the configured-build fixture is written"));
    check(writeFile(join(configuredProject, QStringLiteral("CMakeLists.txt")),
                    QByteArrayLiteral("project(configured)\n")),
          QStringLiteral("the configured-build CMakeLists is written"));
    check(writeFile(join(configuredProject, QStringLiteral("build/debug/compile_commands.json"))),
          QStringLiteral("the configured compile database is written"));
    SuClangdRoot configuredRoot =
        SuClangdRootDiscovery::discover(configuredSource, { { QStringLiteral("configured"), configuredProject } });
    check(configuredRoot.compileCommandsDir.isEmpty(),
          QStringLiteral("walking up does not find a non-conventional build directory"));
    check(SuClangdRootDiscovery::useBuildDirectory(configuredRoot,
                                                   join(configuredProject, QStringLiteral("build/debug"))),
          QStringLiteral("the configured build directory is accepted"));
    check(configuredRoot.compileCommandsDir == join(configuredProject, QStringLiteral("build/debug")),
          QStringLiteral("the configured build directory becomes the compile database"));
    const QString keptDir = configuredRoot.compileCommandsDir;
    check(!SuClangdRootDiscovery::useBuildDirectory(configuredRoot,
                                                    join(configuredProject, QStringLiteral("build/missing"))),
          QStringLiteral("a directory without compile_commands.json is refused"));
    check(configuredRoot.compileCommandsDir == keptDir,
          QStringLiteral("a refused build directory leaves the root unchanged"));

    return failures == 0 ? 0 : 1;
}
