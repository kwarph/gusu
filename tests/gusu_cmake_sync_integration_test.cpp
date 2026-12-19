// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// End to end: the synchronizer edits a real CMakeLists.txt, and the real cmake accepts it.
// Skips (77) when cmake or a C++ compiler is missing.

#include "SuCmakeProjectSync.h"

#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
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
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

int configure(const QString& cmake, const QString& source, const QString& build, QString* output)
{
    QProcess process;
    process.setWorkingDirectory(source);
    process.start(cmake, { QStringLiteral("-S"), source, QStringLiteral("-B"), build,
                           QStringLiteral("-DCMAKE_BUILD_TYPE=Debug") });
    if (!process.waitForFinished(120000))
    {
        process.kill();
        return -1;
    }
    *output = QString::fromUtf8(process.readAllStandardOutput()) + QString::fromUtf8(process.readAllStandardError());
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cmake-sync-integration-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString cmake = QStandardPaths::findExecutable(QStringLiteral("cmake"));
    const QString compiler = QStandardPaths::findExecutable(QStringLiteral("c++"));
    if (cmake.isEmpty() || compiler.isEmpty())
    {
        QTextStream { stdout } << "skip: cmake or a C++ compiler is not available\n";
        return 77;
    }

    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString workspaceName = QStringLiteral("cmake-sync-integration-%1").arg(QCoreApplication::applicationPid());
    QString error;
    if (!SuWorkspacePaths::ensure(workspaceName, &error) ||
        !SuProjectManager::instance()->initialize(workspaceName, &error))
    {
        QTextStream { stderr } << "FAIL: cannot open the workspace: " << error << '\n';
        return 1;
    }

    TestProjectCreator creator;
    SuProject* project = creator.create(QStringLiteral("integration"),
                                        QDir { temporary.path() }.filePath(QStringLiteral("integration")), &error);
    if (!project || !SuProjectManager::instance()->add(project).first)
    {
        QTextStream { stderr } << "FAIL: cannot create the project: " << error << '\n';
        return 1;
    }

    const QString root = project->location();
    const QString buildFile = QDir { root }.filePath(QStringLiteral("CMakeLists.txt"));
    const QString buildDirectory = QDir { temporary.path() }.filePath(QStringLiteral("build"));

    check(writeFile(QDir { root }.filePath(QStringLiteral("main.cpp")), QByteArray { "int main() { return 0; }\n" }),
          QStringLiteral("the main source is written"));
    check(writeFile(buildFile, QByteArray { "cmake_minimum_required(VERSION 3.20)\n"
                                            "project(integration LANGUAGES CXX)\n"
                                            "add_executable(integration main.cpp)\n" }),
          QStringLiteral("the build file is written"));

    // The baseline configures.
    QString output;
    check(configure(cmake, root, buildDirectory, &output) == 0,
          QStringLiteral("the baseline project configures: %1").arg(output.right(400)));

    // Add a source through the synchronizer and configure again.
    const QString util = QDir { root }.filePath(QStringLiteral("util.cpp"));
    check(writeFile(util, QByteArray { "int util() { return 1; }\n" }), QStringLiteral("the new source is written"));
    SuCmakeProjectSync sync;
    sync.pathsCreated({ util });
    QFile file { buildFile };
    check(file.open(QIODevice::ReadOnly), QStringLiteral("the edited build file is readable"));
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    check(text.contains(QStringLiteral("util.cpp")), QStringLiteral("the synchronizer added the source"));
    check(configure(cmake, root, buildDirectory, &output) == 0,
          QStringLiteral("cmake accepts the edited build file: %1").arg(output.right(400)));

    // Remove it again and configure once more.
    QFile::remove(util);
    sync.pathsRemoved({ util });
    check(configure(cmake, root, buildDirectory, &output) == 0,
          QStringLiteral("cmake accepts the build file after the removal: %1").arg(output.right(400)));

    return failures == 0 ? 0 : 1;
}
