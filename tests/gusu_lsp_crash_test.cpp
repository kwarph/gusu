// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A crashing server restarts once, then stops automatic restarts instead of looping. The
// session is still torn down cleanly afterwards.

#include "TestPluginPaths.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuServices.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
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

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 10000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

int occurrences(const QString& text, const QString& needle)
{
    int count = 0;
    int from = 0;
    for (;;)
    {
        const int index = text.indexOf(needle, from);
        if (index < 0)
        {
            return count;
        }
        ++count;
        from = index + needle.size();
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-lsp-crash-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString sourcePath = directory.path() + QStringLiteral("/a.cpp");
    const QString sourceText = QStringLiteral("int main() { return 0; }\n");
    check(writeFile(sourcePath, sourceText.toUtf8()), QStringLiteral("the source fixture is written"));
    check(writeFile(directory.path() + QStringLiteral("/.clangd"), QByteArray { "CompileFlags:\n  Add: []\n" }),
          QStringLiteral("the .clangd marker is written"));

    const QString transcriptPath = directory.path() + QStringLiteral("/crash-transcript.txt");
    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/lsp/clangd/executable"), QStringLiteral(GUSU_FAKE_LSP));
        settings.setValue(
            QStringLiteral("gusu/lsp/clangd/extraArguments"),
            QStringList { QStringLiteral("--transcript=%1").arg(transcriptPath), QStringLiteral("--crash=always") });
        settings.sync();
    }

    check(loadGusuTestPlugin(QStringLiteral(GUSU_PLUGIN_DIR) + QStringLiteral("/gscppclangd")),
          QStringLiteral("the clangd language plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the language service starts"));
    auto* service = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp });
    check(service != nullptr, QStringLiteral("the language service is reachable"));
    if (!service)
    {
        return 1;
    }

    check(waitFor(
              [&]()
    {
        return service->isAvailable();
    }),
          QStringLiteral("the configured server is available"));
    service->ensureDocumentOpen(sourcePath, sourceText, 1);

    const bool restarted = waitFor([&]()
    {
        return occurrences(readFile(transcriptPath), QStringLiteral("start ")) >= 2;
    });
    check(restarted, QStringLiteral("a crashed server is restarted once"));
    if (!restarted)
    {
        QTextStream { stderr } << "server status: " << service->statusText() << '\n'
                               << "--- fake LSP transcript after startup ---\n"
                               << readFile(transcriptPath) << "\n--- end transcript ---\n";
        SuServices::shutdown();
        return 1;
    }
    check(waitFor(
              [&]()
    {
        return service->statusText().contains(QStringLiteral("repeated"));
    }),
          QStringLiteral("a second crash stops automatic restarts"));

    const int starts = occurrences(readFile(transcriptPath), QStringLiteral("start "));
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 2000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    check(occurrences(readFile(transcriptPath), QStringLiteral("start ")) == starts,
          QStringLiteral("no further restart happens after the crash window is exhausted"));

    if (failures != 0)
    {
        QTextStream { stderr } << "--- fake LSP transcript ---\n"
                               << readFile(transcriptPath) << "\n--- end transcript ---\n";
    }
    service->didClose(sourcePath);
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
