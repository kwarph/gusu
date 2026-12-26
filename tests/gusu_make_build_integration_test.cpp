// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A real GNU make build/clean round trip through the adapter's command lists. Skips (77) when
// make or a C++ compiler is not installed.

#include "SuCppMakeBuildSystem.h"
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

    const QString make = QStandardPaths::findExecutable(QStringLiteral("make"));
    const QString compiler = QStandardPaths::findExecutable(QStringLiteral("c++"));
    if (make.isEmpty() || compiler.isEmpty())
    {
        QTextStream { stdout } << "skipped: make/c++ not installed\n";
        return 77;
    }

    QTemporaryDir directory;
    const QString projectDirectory = directory.path();
    const QString suffix = gusuTestExecutableSuffix();
    const QByteArray makefile { "CXX ?= c++\n"
                                "CXXFLAGS ?= -std=c++17 -Wall\n"
                                "TARGET := makeint-app\n"
                                "OBJECTS := main.o\n"
                                "\n"
                                "all: $(TARGET)\n"
                                "\n"
                                "$(TARGET): $(OBJECTS)\n"
                                "\t$(CXX) $(CXXFLAGS) -o $@ $^\n"
                                "\n"
                                "main.o: main.cpp\n"
                                "\t$(CXX) $(CXXFLAGS) -c -o $@ $<\n"
                                "\n"
                                "clean:\n"
                                "\t$(RM) $(OBJECTS) $(TARGET)\n"
                                "\n"
                                ".PHONY: all clean\n" };
    check(writeFile(QDir { projectDirectory }.filePath(QStringLiteral("Makefile")), makefile) &&
              writeFile(QDir { projectDirectory }.filePath(QStringLiteral("main.cpp")),
                        QByteArray { "int main() { return 0; }\n" }),
          QStringLiteral("the Make project fixtures are written"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("makeint");
    request.projectDirectory = projectDirectory;
    request.configuration.id = QStringLiteral("debug");
    request.configuration.displayName = QStringLiteral("Debug");
    request.configuration.buildType = QStringLiteral("Debug");
    request.configuration.buildDirectory = QDir { projectDirectory }.filePath(QStringLiteral("build/debug"));
    request.tools.insert(QStringLiteral("make"), make);
    request.tools.insert(QStringLiteral("c++"), compiler);

    SuCppMakeBuildSystem adapter;
    check(adapter.isConfigured(request), QStringLiteral("the Makefile marks the project configured"));

    QString output;
    int exitCode = run(adapter.buildCommands(request).first(), &output);
    check(exitCode == 0, QStringLiteral("make succeeds: %1").arg(output.section(QLatin1Char('\n'), -3)));

    const QString executable = QDir { projectDirectory }.filePath(QStringLiteral("makeint-app") + suffix);
    check(QFileInfo { executable }.isFile(), QStringLiteral("make produced the target binary"));

    const QList<SuBuildArtifact> artifacts = adapter.artifacts(request);
    bool found = false;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        if (artifact.path == executable)
        {
            found = true;
        }
    }
    check(found, QStringLiteral("the Makefile TARGET becomes an artifact"));

    const QList<SuBuildCommand> clean = adapter.cleanCommands(request);
    check(!clean.isEmpty(), QStringLiteral("the clean target is available"));
    exitCode = run(clean.first(), &output);
    check(exitCode == 0, QStringLiteral("make clean succeeds"));
    check(!QFileInfo { executable }.exists(), QStringLiteral("clean removes the target binary"));

    // Bear-based compile_commands generation is optional; exercise it when the tool exists.
    const QString bear = QStandardPaths::findExecutable(QStringLiteral("bear"));
    if (bear.isEmpty())
    {
        QTextStream { stdout } << "skipped: bear not installed\n";
    }
    else
    {
        SuBuildRequest configureRequest = request;
        configureRequest.action = SuBuildAction::Configure;
        configureRequest.tools.insert(QStringLiteral("bear"), bear);
        configureRequest.configuration.options.insert(QStringLiteral("exportCompileCommands"), true);

        QString validationError;
        check(adapter.validate(configureRequest, &validationError),
              QStringLiteral("the resolved Bear validates: %1").arg(validationError));
        const QList<SuBuildCommand> bearConfigure = adapter.configureCommands(configureRequest);
        check(bearConfigure.size() == 1 && bearConfigure.first().program == bear,
              QStringLiteral("Configure is a Bear-wrapped make command"));

        exitCode = run(bearConfigure.first(), &output);
        check(exitCode == 0, QStringLiteral("bear -- make succeeds: %1").arg(output.section(QLatin1Char('\n'), -3)));

        const QString compileCommands = QDir { projectDirectory }.filePath(QStringLiteral("compile_commands.json"));
        QFile file { compileCommands };
        const bool readable = file.open(QIODevice::ReadOnly);
        check(readable && QString::fromUtf8(file.readAll()).contains(QStringLiteral("main.cpp")),
              QStringLiteral("Bear writes compile_commands.json with the compiled source"));
    }

    return failures == 0 ? 0 : 1;
}
