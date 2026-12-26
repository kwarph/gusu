// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// CMake File API artifact reader and CTest registry parser.

#include "SuCmakeFileApi.h"
#include "SuCmakeTestRegistry.h"
#include "TestTools.h"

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

bool writeFile(const QString& path, const QByteArray& data, bool executable = false)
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

QString canonical(const QString& path)
{
    const QString value = QFileInfo { path }.canonicalFilePath();
    return value.isEmpty() ? QFileInfo { path }.absoluteFilePath() : value;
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

    const QDir build { temporary.path() };
    const QString appPath = gusuTestInstallTool(build.filePath(QStringLiteral("Debug")), QStringLiteral("app"));
    check(!appPath.isEmpty(), QStringLiteral("app artifact is written"));
#if defined(Q_OS_WIN)
    const QString libraryFile = QStringLiteral("Debug/lib.dll");
#elif defined(Q_OS_MACOS)
    const QString libraryFile = QStringLiteral("Debug/liblib.dylib");
#else
    const QString libraryFile = QStringLiteral("Debug/liblib.so");
#endif
    const QString libPath = build.filePath(libraryFile);
    check(writeFile(libPath, QByteArrayLiteral("library")), QStringLiteral("library artifact is written"));
    QString appRelative = QDir { build.absolutePath() }.relativeFilePath(appPath);
    QString libRelative = QDir { build.absolutePath() }.relativeFilePath(libPath);
    appRelative.replace(QLatin1Char('\\'), QLatin1Char('/'));
    libRelative.replace(QLatin1Char('\\'), QLatin1Char('/'));

    QString error;
    check(SuCmakeFileApi::writeQuery(build.absolutePath(), &error),
          QStringLiteral("File API query is written: %1").arg(error));
    const QString queryPath =
        build.filePath(QStringLiteral(".cmake/api/v1/query/client-gusu/query.json"));
    check(QFileInfo { queryPath }.isFile(), QStringLiteral("File API query file exists"));

    const QString reply = build.filePath(QStringLiteral(".cmake/api/v1/reply"));
    QDir {}.mkpath(reply);
    check(writeFile(QDir { reply }.filePath(QStringLiteral("codemodel-v2-test.json")),
                    QByteArrayLiteral(R"({
  "kind": "codemodel",
  "version": { "major": 2, "minor": 8 },
  "configurations": [
    {
      "name": "Debug",
      "targets": [
        { "name": "app", "jsonFile": "target-app-Debug-test.json" },
        { "name": "lib", "jsonFile": "target-lib-Debug-test.json" }
      ]
    }
  ]
})")),
          QStringLiteral("codemodel reply is written"));
    check(writeFile(QDir { reply }.filePath(QStringLiteral("target-app-Debug-test.json")), QStringLiteral(R"({
  "name": "app",
  "type": "EXECUTABLE",
  "artifacts": [ { "path": "%1" } ]
})")
                                                                                               .arg(appRelative)
                                                                                               .toUtf8()),
          QStringLiteral("app target reply is written"));
    check(writeFile(QDir { reply }.filePath(QStringLiteral("target-lib-Debug-test.json")), QStringLiteral(R"({
  "name": "lib",
  "type": "SHARED_LIBRARY",
  "artifacts": [ { "path": "%1" } ]
})")
                                                                                               .arg(libRelative)
                                                                                               .toUtf8()),
          QStringLiteral("library target reply is written"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("project");
    request.configuration.id = QStringLiteral("debug");
    request.configuration.displayName = QStringLiteral("Debug");
    request.configuration.buildDirectory = build.absolutePath();

    const QList<SuBuildArtifact> artifacts = SuCmakeFileApi::artifacts(request);
    check(artifacts.size() == 2, QStringLiteral("File API returns both target artifacts"));
    bool sawApp = false;
    bool sawLibrary = false;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        if (artifact.path == appPath)
        {
            sawApp = artifact.kind == SuBuildArtifactKind::Executable &&
                     artifact.configurationId == QStringLiteral("debug") &&
                     artifact.configurationLabel == QStringLiteral("Debug");
        }
        if (artifact.path == libPath)
        {
            sawLibrary = artifact.kind == SuBuildArtifactKind::SharedLibrary;
        }
    }
    check(sawApp, QStringLiteral("app is an executable in the Debug configuration"));
    check(sawLibrary, QStringLiteral("shared library kind is preserved"));

    check(writeFile(build.filePath(QStringLiteral("CTestTestfile.cmake")),
                    QStringLiteral("add_test(\"app_test\" \"%1\")\n").arg(appPath).toUtf8()),
          QStringLiteral("CTest test file is written"));
    const QHash<QString, QStringList> tests = SuCmakeTestRegistry::testExecutables(build.absolutePath());
    check(tests.size() == 1, QStringLiteral("one test executable is registered"));
    check(tests.value(canonical(appPath)).contains(QStringLiteral("app_test")),
          QStringLiteral("CTest name is mapped to the executable path"));

    check(writeFile(build.filePath(QStringLiteral("CTestTestfile.cmake")),
                    QStringLiteral("add_test(\"app_test\" NOT_AVAILABLE)\n").toUtf8()),
          QStringLiteral("CTest test file is rewritten with an unavailable test"));
    check(SuCmakeTestRegistry::testExecutables(build.absolutePath()).isEmpty(),
          QStringLiteral("NOT_AVAILABLE tests are ignored"));

    // A main application can be registered as an argument-taking smoke test. Only a bare
    // command identifies a test executable; the application stays an application.
    check(writeFile(build.filePath(QStringLiteral("CTestTestfile.cmake")),
                    QStringLiteral("add_test(\"app_help\" \"%1\" \"--help\")\n"
                                   "add_test(\"app_test\" \"%1\")\n")
                        .arg(appPath)
                        .toUtf8()),
          QStringLiteral("CTest test file is rewritten with an argument-taking application test"));
    const QHash<QString, QStringList> mixedTests =
        SuCmakeTestRegistry::testExecutables(build.absolutePath());
    check(mixedTests.value(canonical(appPath)) == QStringList { QStringLiteral("app_test") },
          QStringLiteral("only the bare test invocation marks the executable as a test"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
