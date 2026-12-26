// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A real Meson configure/build/clean round trip through the adapter's command lists. Skips
// (77) when meson or ninja is not installed.

#include "SuCppMesonBuildSystem.h"
#include "TestTools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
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
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

int run(const SuBuildCommand& command, QString* output)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (auto it = command.environment.cbegin(); it != command.environment.cend(); ++it)
    {
        environment.insert(it.key(), it.value());
    }
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(command.workingDirectory);
    process.start(command.program, command.arguments);
    if (!process.waitForStarted(30000) || !process.waitForFinished(180000))
    {
        if (output)
        {
            *output = QStringLiteral("process did not finish: %1").arg(process.errorString());
        }
        return -1;
    }

    if (output)
    {
        *output =
            QString::fromUtf8(process.readAllStandardOutput()) + QString::fromUtf8(process.readAllStandardError());
    }
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    const QString meson = QStandardPaths::findExecutable(QStringLiteral("meson"));
    const QString ninja = QStandardPaths::findExecutable(QStringLiteral("ninja"));
    if (meson.isEmpty() || ninja.isEmpty())
    {
        QTextStream { stdout } << "skipped: meson/ninja not installed\n";
        return 77;
    }

    QTemporaryDir directory;
    const QString projectDirectory = directory.path();
    const QString suffix = gusuTestExecutableSuffix();
    check(writeFile(QDir { projectDirectory }.filePath(QStringLiteral("meson.build")),
                    QByteArray { "project('mesonint', 'c')\n"
                                 "executable('mesonint-app', 'main.c')\n"
                                 "test('mesonint-test', executable('mesonint-test-bin', 'test.c'))\n" }) &&
              writeFile(QDir { projectDirectory }.filePath(QStringLiteral("main.c")),
                        QByteArray { "#include <stdio.h>\nint main(void) { return 0; }\n" }) &&
              writeFile(QDir { projectDirectory }.filePath(QStringLiteral("test.c")),
                        QByteArray { "int main(void) { return 0; }\n" }),
          QStringLiteral("the Meson project fixtures are written"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("mesonint");
    request.projectDirectory = projectDirectory;
    request.configuration.id = QStringLiteral("debug");
    request.configuration.displayName = QStringLiteral("Debug");
    request.configuration.buildType = QStringLiteral("Debug");
    request.configuration.buildDirectory = QDir { projectDirectory }.filePath(QStringLiteral("build/debug"));
    request.tools.insert(QStringLiteral("meson"), meson);
    request.tools.insert(QStringLiteral("ninja"), ninja);

    SuCppMesonBuildSystem adapter;
    QString output;
    int exitCode = run(adapter.configureCommands(request).first(), &output);
    check(exitCode == 0, QStringLiteral("meson setup succeeds: %1").arg(output.section(QLatin1Char('\n'), -3)));
    check(adapter.isConfigured(request), QStringLiteral("the configured Meson tree is detected"));

    exitCode = run(adapter.buildCommands(request).first(), &output);
    check(exitCode == 0, QStringLiteral("meson compile succeeds: %1").arg(output.section(QLatin1Char('\n'), -3)));

    const QList<SuBuildArtifact> artifacts = adapter.artifacts(request);
    QStringList names;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        names.append(artifact.targetName);
    }
    check(names.contains(QStringLiteral("mesonint-app")),
          QStringLiteral("introspection finds the built executable: %1").arg(names.join(QLatin1String(", "))));

    const QHash<QString, QStringList> tests = adapter.testExecutables(request);
    bool foundTest = false;
    for (auto it = tests.cbegin(); it != tests.cend(); ++it)
    {
        if (it.value().contains(QStringLiteral("mesonint-test")) &&
            QFileInfo { it.key() }.fileName() == QStringLiteral("mesonint-test-bin") + suffix)
        {
            foundTest = true;
        }
    }
    check(foundTest, QStringLiteral("introspection maps the registered Meson test"));

    exitCode = run(adapter.cleanCommands(request).first(), &output);
    check(exitCode == 0, QStringLiteral("meson compile --clean succeeds"));
    check(!QFileInfo { QDir { request.configuration.buildDirectory }.filePath(QStringLiteral("mesonint-app") + suffix) }
               .exists(),
          QStringLiteral("clean removes the built executable"));

    return failures == 0 ? 0 : 1;
}
