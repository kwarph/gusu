// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python language service against the deterministic fake language server: server selection via
// the configured tool, root discovery, diagnostics and the interpreter passed as pythonPath.

#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "TestPluginPaths.h"
#include "TestTools.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwPluginLoader.h>

#include <functional>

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
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

QString readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString {};
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-analyzer-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = gusuTestPythonExecutable();
    if (python.isEmpty())
    {
        QTextStream { stderr } << "skip: no Python 3 interpreter on PATH\n";
        return 77;
    }

    QTemporaryDir directory;
    const QString project = directory.path() + QStringLiteral("/app");
    const QString venv = project + QStringLiteral("/.venv");
    const QString venvPython = gusuTestVenvPython(venv);
    check(writeFile(project + QStringLiteral("/pyproject.toml"), QByteArrayLiteral("[project]\nname = \"app\"\n")),
          QStringLiteral("the project marker is written"));
    if (!gusuTestCreateVenv(python, venv))
    {
        QTextStream { stderr } << "skip: python -m venv is unavailable\n";
        return 77;
    }

    const QString source = project + QStringLiteral("/main.py");
    check(writeFile(source, QByteArrayLiteral("def main():\n    error_here\n")),
          QStringLiteral("the Python fixture is written"));
    const QString transcript = directory.path() + QStringLiteral("/transcript.txt");

    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/python/tools/basedpyright/executable"), QStringLiteral(GUSU_FAKE_LSP));
        settings.setValue(QStringLiteral("gusu/python/lsp/extraArguments"),
                          QStringList { QStringLiteral("--transcript=%1").arg(transcript),
                                        QStringLiteral("--request-configuration=always") });
        settings.sync();
    }

    check(loadGusuTestPlugin(QStringLiteral(GUSU_PLUGIN_DIR) + QStringLiteral("/gspythonanalyzer")),
          QStringLiteral("the Python language-service plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));
    auto* service = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Python });
    check(service != nullptr, QStringLiteral("the Python language service is registered"));
    if (!service)
    {
        return 1;
    }

    int diagnosticsEvents = 0;
    QList<SuDiagnostic> diagnostics;
    QObject::connect(service, &SuLanguageService::diagnosticsPublished, &app,
                     [&](const QString&, const QList<SuDiagnostic>& published, int)
    {
        diagnostics = published;
        ++diagnosticsEvents;
    });

    service->ensureDocumentOpen(source, QStringLiteral("def main():\n    error_here\n"), 1);
    check(waitFor(
              [&]()
    {
        return diagnosticsEvents > 0;
    }),
          QStringLiteral("diagnostics arrive from the Python language server"));
    check(diagnostics.size() == 1 && diagnostics.first().message == QStringLiteral("fake error"),
          QStringLiteral("the diagnostics payload is parsed"));
    check(readFile(transcript).contains(QStringLiteral("didOpen")), QStringLiteral("the server receives didOpen"));
    check(waitFor(
              [&]()
    {
        return readFile(transcript).contains(QStringLiteral("configuration-result"));
    }),
          QStringLiteral("the server requests workspace configuration"));
    QString configuredPythonPath;
    for (const QString& line : readFile(transcript).split(QLatin1Char('\n')))
    {
        if (!line.startsWith(QStringLiteral("configuration-result ")))
        {
            continue;
        }
        const QJsonDocument result =
            QJsonDocument::fromJson(line.mid(QStringLiteral("configuration-result ").size()).toUtf8());
        if (result.isArray() && !result.array().isEmpty())
        {
            configuredPythonPath = result.array().first().toObject().value(QStringLiteral("pythonPath")).toString();
        }
    }
    check(configuredPythonPath == QFileInfo { venvPython }.absoluteFilePath(),
          QStringLiteral("the project interpreter is passed as pythonPath"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
