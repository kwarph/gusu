// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python interpreter model: probing, project environments, the interpreter store, PyCharm-style
// tool lookup (Env -> PATH -> uvx), and root discovery.

#include "SuPythonRootDiscovery.h"
#include "SuPythonInterpreterScanner.h"
#include "SuPythonTool.h"
#include "SuInterpreterStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwSettings.h>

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

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(content) == content.size();
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-interpreter-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = !QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty() ?
                               QStandardPaths::findExecutable(QStringLiteral("python3")) :
                               QStandardPaths::findExecutable(QStringLiteral("python"));
    if (python.isEmpty())
    {
        QTextStream { stderr } << "skip: no Python interpreter on PATH\n";
        return 77;
    }

    const SuInterpreterEntry probed = SuPythonInterpreterScanner::probe(python);
    check(probed.isValid(), QStringLiteral("a system interpreter is probed"));
    check(probed.executable == QFileInfo { python }.absoluteFilePath(),
          QStringLiteral("the probe keeps the interpreter path"));
    check(!probed.version.isEmpty() && !probed.abi.isEmpty(), QStringLiteral("the probe fills version and ABI"));
    check(probed.kind == QStringLiteral("System"), QStringLiteral("a system Python is classified as System"));

    SuInterpreterStore::setEntries(QStringLiteral("python"), { probed });
    const SuInterpreterEntry stored = SuInterpreterStore::entry(QStringLiteral("python"), probed.id);
    check(stored.executable == probed.executable && stored.version == probed.version,
          QStringLiteral("SuInterpreterStore round-trips the entry"));

    QTemporaryDir directory;
    const QString project = directory.path() + QStringLiteral("/app");
    const QString venv = project + QStringLiteral("/.venv");
    const QString venvPython = venv + QStringLiteral("/bin/python");
    check(writeFile(project + QStringLiteral("/pyproject.toml"), QByteArrayLiteral("[project]\nname = \"app\"\n")),
          QStringLiteral("the project marker is written"));
    QDir {}.mkpath(QFileInfo { venvPython }.absolutePath());
    check(QFile::link(python, venvPython), QStringLiteral("the virtualenv interpreter link is created"));
    check(writeFile(venv + QStringLiteral("/pyvenv.cfg"),
                    QStringLiteral("home = %1\n").arg(QFileInfo { python }.absolutePath()).toUtf8()),
          QStringLiteral("the virtualenv marker is written"));

    const QList<SuInterpreterEntry> projectEntries = SuPythonInterpreterScanner::projectEnvironments(project);
    bool sawVenv = false;
    for (const SuInterpreterEntry& entry : projectEntries)
    {
        sawVenv = sawVenv || (entry.kind == QStringLiteral("Virtualenv") &&
                              QDir::cleanPath(entry.environmentPath) == QDir::cleanPath(venv));
    }
    check(sawVenv, QStringLiteral("a project .venv is discovered as a Virtualenv"));

    SuInterpreterEntry venvEntry;
    for (const SuInterpreterEntry& entry : projectEntries)
    {
        if (entry.kind == QStringLiteral("Virtualenv"))
        {
            venvEntry = entry;
            break;
        }
    }
    const QString toolPath = venv + QStringLiteral("/bin/basedpyright-langserver");
    check(writeFile(toolPath, QByteArrayLiteral("#!/bin/sh\nexit 0\n")), QStringLiteral("the tool fixture is written"));
    QFile::setPermissions(toolPath, QFile::permissions(toolPath) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
    const SuPythonToolSpec spec = SuPythonTool::typeChecker(QStringLiteral("basedpyright"));
    const SuPythonToolLocation envLocation = SuPythonTool::locate(spec, venvEntry, project);
    check(envLocation.source == QStringLiteral("env") &&
              envLocation.program == QFileInfo { toolPath }.absoluteFilePath() &&
              envLocation.arguments.contains(QStringLiteral("--stdio")),
          QStringLiteral("the tool lookup finds the tool in the interpreter environment first"));

    const QString configuredPath = directory.path() + QStringLiteral("/custom-tool");
    check(writeFile(configuredPath, QByteArrayLiteral("#!/bin/sh\nexit 0\n")),
          QStringLiteral("the configured tool fixture is written"));
    QFile::setPermissions(configuredPath,
                          QFile::permissions(configuredPath) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
    SuPythonToolSettings::setExecutableOverride(QStringLiteral("basedpyright"), configuredPath);
    const SuPythonToolLocation configuredLocation = SuPythonTool::locate(spec, venvEntry, project);
    check(configuredLocation.source == QStringLiteral("configured") &&
              configuredLocation.program == QFileInfo { configuredPath }.absoluteFilePath(),
          QStringLiteral("an explicit executable override wins over Env/PATH/uvx"));
    SuPythonToolSettings::setExecutableOverride(QStringLiteral("basedpyright"), {});

    const QString nested = project + QStringLiteral("/src/main.py");
    check(writeFile(nested, QByteArrayLiteral("print('hi')\n")), QStringLiteral("the source fixture is written"));
    const QList<SuLspProject> projects { { QStringLiteral("app"), project } };
    const SuLspRoot root = SuPythonRootDiscovery::discover(nested, projects);
    check(root.root == project && root.projectName == QStringLiteral("app"),
          QStringLiteral("pyproject.toml is the Python root and carries the project name"));

    return failures == 0 ? 0 : 1;
}
