// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Artifact scanner: native executable detection, pruning, configuration grouping.

#include "SuBuildArtifactScanner.h"
#include "TestTools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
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

bool writeFile(const QString& path, const QByteArray& data, bool executable)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    if (file.write(data) != data.size())
    {
        return false;
    }
    file.close();
    if (executable)
    {
        return file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                   QFile::ReadGroup | QFile::ReadOther);
    }
    return true;
}

SuBuildRequest requestFor(const QString& projectDirectory, const QString& configurationId,
                          const QString& buildDirectory)
{
    SuBuildRequest request;
    request.projectName = QStringLiteral("project");
    request.projectDirectory = projectDirectory;
    request.configuration.id = configurationId;
    request.configuration.displayName = SuBuildArtifact::configurationLabelFor(configurationId);
    request.configuration.buildType = SuBuildArtifact::configurationLabelFor(configurationId);
    request.configuration.buildDirectory = buildDirectory;
    return request;
}

QStringList paths(const QList<SuBuildArtifact>& artifacts)
{
    QStringList result;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        result.append(artifact.path);
    }
    return result;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));
    if (!temporary.isValid())
    {
        return 1;
    }

    const QDir root { temporary.path() };
    const QString debugRoot = root.filePath(QStringLiteral("build/debug"));
    const QString releaseRoot = root.filePath(QStringLiteral("build/release"));

    const QString debugApp =
        gusuTestInstallTool(QDir { debugRoot }.filePath(QStringLiteral("bin")), QStringLiteral("app"));
    const QString debugTest =
        gusuTestInstallTool(QDir { debugRoot }.filePath(QStringLiteral("bin")), QStringLiteral("app_test"));
    check(!debugApp.isEmpty(), QStringLiteral("debug app is written"));
    check(!debugTest.isEmpty(), QStringLiteral("debug test is written"));
    check(writeFile(QDir { debugRoot }.filePath(QStringLiteral("lib/libfoo.so")),
                    QByteArrayLiteral("\x7f"
                                      "ELF"),
                    true),
          QStringLiteral("shared library is written"));
    check(writeFile(QDir { debugRoot }.filePath(QStringLiteral("CMakeFiles/probe")),
                    QByteArrayLiteral("\x7f"
                                      "ELF"),
                    true),
          QStringLiteral("CMake probe is written"));
    check(writeFile(QDir { debugRoot }.filePath(QStringLiteral("scripts/run.sh")),
                    QByteArrayLiteral("#!/bin/sh\nexit 0\n"), true),
          QStringLiteral("script is written"));
    check(writeFile(QDir { debugRoot }.filePath(QStringLiteral("bin/notes.txt")),
                    QByteArrayLiteral("not an executable\n"), false),
          QStringLiteral("plain file is written"));
    const QString releaseApp =
        gusuTestInstallTool(QDir { releaseRoot }.filePath(QStringLiteral("bin")), QStringLiteral("app"));
    check(!releaseApp.isEmpty(), QStringLiteral("release app is written"));

    QString error;
    const QList<SuBuildArtifact> debug = SuBuildArtifactScanner::scan(
        requestFor(temporary.path(), QStringLiteral("debug"), debugRoot), &error);
    check(error.isEmpty(), QStringLiteral("debug scan has no error"));
    check(debug.size() == 2, QStringLiteral("debug scan finds only native executables"));
    const QStringList debugNames = paths(debug);
    check(debugNames.contains(debugApp), QStringLiteral("debug app is found"));
    check(debugNames.contains(debugTest), QStringLiteral("debug test is found"));
    check(!debugNames.contains(QDir { debugRoot }.filePath(QStringLiteral("lib/libfoo.so"))),
          QStringLiteral("shared library is excluded"));
    check(!debugNames.contains(QDir { debugRoot }.filePath(QStringLiteral("CMakeFiles/probe"))),
          QStringLiteral("CMake probe is pruned"));
    check(!debugNames.contains(QDir { debugRoot }.filePath(QStringLiteral("scripts/run.sh"))),
          QStringLiteral("script is excluded by signature"));
    for (const SuBuildArtifact& artifact : debug)
    {
        check(artifact.configurationId == QStringLiteral("debug"), QStringLiteral("debug configuration is assigned"));
        check(artifact.configurationLabel == QStringLiteral("Debug"), QStringLiteral("debug label is assigned"));
        check(artifact.kind == SuBuildArtifactKind::Executable, QStringLiteral("artifact is executable kind"));
        check(artifact.discovery == QStringLiteral("scan"), QStringLiteral("discovery source is scan"));
    }

    const QList<SuBuildArtifact> release = SuBuildArtifactScanner::scan(
        requestFor(temporary.path(), QStringLiteral("release"), releaseRoot), &error);
    check(release.size() == 1, QStringLiteral("release scan finds one executable"));
    if (!release.isEmpty())
    {
        check(release.first().path == releaseApp, QStringLiteral("release app path is correct"));
        check(release.first().configurationId == QStringLiteral("release"),
              QStringLiteral("release configuration is assigned"));
        check(release.first().configurationLabel == QStringLiteral("Release"),
              QStringLiteral("release label is assigned"));
    }

    const QString multiRoot = root.filePath(QStringLiteral("multi"));
    const QString multiDebug =
        gusuTestInstallTool(QDir { multiRoot }.filePath(QStringLiteral("Debug")), QStringLiteral("app"));
    const QString multiRelease =
        gusuTestInstallTool(QDir { multiRoot }.filePath(QStringLiteral("Release")), QStringLiteral("app"));
    check(!multiDebug.isEmpty(), QStringLiteral("multi-config debug app is written"));
    check(!multiRelease.isEmpty(), QStringLiteral("multi-config release app is written"));
    const QList<SuBuildArtifact> multi = SuBuildArtifactScanner::scan(
        requestFor(temporary.path(), QStringLiteral("debug"), multiRoot), &error);
    check(multi.size() == 2, QStringLiteral("multi-config scan finds both configurations"));
    QSet<QString> configurations;
    for (const SuBuildArtifact& artifact : multi)
    {
        configurations.insert(artifact.configurationId);
    }
    check(configurations.contains(QStringLiteral("debug")) && configurations.contains(QStringLiteral("release")),
          QStringLiteral("multi-config paths are classified by their configuration segment"));

    check(!SuBuildArtifactScanner::isNativeExecutable(QDir { debugRoot }.filePath(QStringLiteral("scripts/run.sh"))),
          QStringLiteral("script does not pass the native executable check"));
    check(SuBuildArtifactScanner::isNativeExecutable(debugApp),
          QStringLiteral("a native executable passes the native executable check"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
