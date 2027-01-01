// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional real rust-analyzer integration: document sync, diagnostics, hover, definition,
// document symbols and completion. Skipped (exit 77) when rust-analyzer or cargo is missing.

#include "TestPluginPaths.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuServices.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QTemporaryDir>
#include <QTimer>

#include <QcwPluginLoader.h>

#include <functional>
#include <utility>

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

bool writeFile(const QString& path, const QByteArray& contents)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

bool rustAnalyzerUsable()
{
    const QString analyzer = QStandardPaths::findExecutable(QStringLiteral("rust-analyzer"));
    if (analyzer.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("cargo")).isEmpty())
    {
        return false;
    }
    QProcess process;
    process.start(analyzer, { QStringLiteral("--version") });
    if (!process.waitForStarted(3000) || !process.waitForFinished(3000))
    {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-analyzer-integration-test"));

    if (!rustAnalyzerUsable())
    {
        QTextStream { stdout } << "skip: rust-analyzer or cargo is not installed\n";
        return 77;
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsrustanalyzer")),
          QStringLiteral("the rust-analyzer plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));
    auto* service = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Rust });
    check(service != nullptr, QStringLiteral("the Rust language service is registered under its key"));
    if (!service)
    {
        return 1;
    }
    check(service->isAvailable(), QStringLiteral("rust-analyzer is available"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString manifest = directory.path() + QStringLiteral("/Cargo.toml");
    check(writeFile(manifest, "[package]\nname = \"ra-test\"\nversion = \"0.1.0\"\nedition = \"2021\"\n\n"
                              "[dependencies]\n"),
          QStringLiteral("the Cargo manifest is written"));

    const QString mainPath = directory.path() + QStringLiteral("/src/main.rs");
    const QString mainSource = "fn helper(value: u32) -> u32 {\n"
                               "    value + 1\n"
                               "}\n"
                               "\n"
                               "fn main() {\n"
                               "    let x = 1_u32;\n"
                               "    let y = helper(x);\n"
                               "    let _ = y;\n"
                               "}\n"
                               "\n"
                               "fn use_hash_map() {\n"
                               "    let _ = HashM;\n"
                               "}\n";
    check(writeFile(mainPath, mainSource.toUtf8()), QStringLiteral("the Rust fixture is written"));

    // Keep the broken fixture as its own binary target so rust-analyzer loads it with the
    // workspace. A detached open file can be analyzed later, after the workspace is ready; on a
    // loaded CI runner that delay exceeded this test's diagnostic timeout.
    const QString brokenPath = directory.path() + QStringLiteral("/src/bin/broken.rs");
    const QString brokenSource = "fn broken() {\n    let x = ;\n}\n";
    check(writeFile(brokenPath, brokenSource.toUtf8()), QStringLiteral("the broken fixture is written"));

    QList<QPair<QString, QList<SuDiagnostic>>> diagnostics;
    QObject::connect(service, &SuLanguageService::diagnosticsPublished, &app,
                     [&diagnostics](const QString& path, const QList<SuDiagnostic>& items, int)
    {
        diagnostics.append({ path, items });
    });

    QString hoverText;
    QList<SuLocation> definitions;
    QList<SuDocumentSymbol> symbols;
    QList<SuCompletionItem> completions;
    QObject::connect(service, &SuLanguageService::hoverReady, &app, [&hoverText](quint64, const SuHover& hover)
    {
        hoverText = hover.text;
    });
    QObject::connect(service, &SuLanguageService::definitionReady, &app,
                     [&definitions](quint64, const QList<SuLocation>& locations)
    {
        definitions = locations;
    });
    QObject::connect(service, &SuLanguageService::documentSymbolsReady, &app,
                     [&symbols](quint64, const QList<SuDocumentSymbol>& items)
    {
        symbols = items;
    });
    QObject::connect(service, &SuLanguageService::completionReady, &app,
                     [&completions](quint64, const QList<SuCompletionItem>& items)
    {
        completions = items;
    });
    SuCompletionItem resolvedCompletion;
    int completionResolveEvents = 0;
    QObject::connect(service, &SuLanguageService::completionResolved, &app,
                     [&resolvedCompletion, &completionResolveEvents](quint64, const SuCompletionItem& item)
    {
        resolvedCompletion = item;
        ++completionResolveEvents;
    });

    service->ensureDocumentOpen(mainPath, mainSource, 1);
    service->ensureDocumentOpen(brokenPath, brokenSource, 1);

    const auto hasBrokenDiagnostics = [&diagnostics]()
    {
        for (const auto& [path, items] : std::as_const(diagnostics))
        {
            if (path.endsWith(QLatin1String { "broken.rs" }) && !items.isEmpty())
            {
                return true;
            }
        }
        return false;
    };
    const bool gotBrokenDiagnostics = waitFor(hasBrokenDiagnostics, 120000);
    int receivedDiagnostics = 0;
    for (const auto& [path, items] : std::as_const(diagnostics))
    {
        Q_UNUSED(path)
        receivedDiagnostics += items.size();
    }
    check(gotBrokenDiagnostics,
          QStringLiteral("rust-analyzer publishes a syntax-error diagnostic for an open file (received %1 diagnostics)")
              .arg(receivedDiagnostics));
    bool sawError = false;
    for (const auto& [path, items] : std::as_const(diagnostics))
    {
        Q_UNUSED(path)
        for (const SuDiagnostic& diagnostic : items)
        {
            sawError = sawError || diagnostic.severity == SuDiagnosticSeverity::Error;
        }
    }
    check(sawError, QStringLiteral("the published diagnostic is an error"));

    const int helperOffset = mainSource.indexOf(QStringLiteral("helper(x)")) + 1;
    SuTextPosition helperPosition;
    helperPosition.line = mainSource.left(helperOffset).count(QLatin1Char('\n'));
    helperPosition.character = helperOffset - (mainSource.lastIndexOf(QLatin1Char('\n'), helperOffset - 1) + 1);
    check(service->requestHover(mainPath, helperPosition) != 0, QStringLiteral("hover request is scheduled"));
    check(waitFor([&hoverText]() { return !hoverText.isEmpty(); }, 20000),
          QStringLiteral("hover returns the helper signature"));
    check(service->requestDefinition(mainPath, helperPosition) != 0, QStringLiteral("definition request is scheduled"));
    check(waitFor([&definitions]() { return !definitions.isEmpty(); }, 20000),
          QStringLiteral("definition returns the helper location"));
    if (!definitions.isEmpty())
    {
        check(definitions.first().path == mainPath, QStringLiteral("the definition is in main.rs"));
    }

    check(service->requestDocumentSymbols(mainPath) != 0, QStringLiteral("documentSymbols request is scheduled"));
    check(waitFor([&symbols]() { return symbols.size() >= 2; }, 20000),
          QStringLiteral("documentSymbols returns helper and main"));

    // Completion right after `let y = `.
    const int completionOffset = mainSource.indexOf(QStringLiteral("helper(x)")) - 4;
    SuTextPosition completionPosition;
    completionPosition.line = mainSource.left(completionOffset).count(QLatin1Char('\n'));
    completionPosition.character =
        completionOffset - (mainSource.lastIndexOf(QLatin1Char('\n'), completionOffset - 1) + 1);
    check(service->requestCompletion(mainPath, completionPosition) != 0,
          QStringLiteral("completion request is scheduled"));
    check(waitFor([&completions]() { return !completions.isEmpty(); }, 30000),
          QStringLiteral("completion returns candidates"));

    // Auto-import: rust-analyzer only offers HashMap because the client advertises resolve
    // support, and the `use` edit arrives on completionItem/resolve.
    const int importOffset = mainSource.indexOf(QStringLiteral("HashM")) + 5;
    SuTextPosition importPosition;
    importPosition.line = mainSource.left(importOffset).count(QLatin1Char('\n'));
    importPosition.character = importOffset - (mainSource.lastIndexOf(QLatin1Char('\n'), importOffset - 1) + 1);
    const auto hasImportCompletion = [&completions]()
    {
        for (const SuCompletionItem& item : std::as_const(completions))
        {
            if (item.label.contains(QStringLiteral("HashMap")))
            {
                return true;
            }
        }
        return false;
    };
    QElapsedTimer importTimer;
    importTimer.start();
    while (!hasImportCompletion() && importTimer.elapsed() < 30000)
    {
        completions.clear();
        service->requestCompletion(mainPath, importPosition);
        waitFor([&completions]()
        {
            return !completions.isEmpty();
        }, 3000);
    }
    check(hasImportCompletion(), QStringLiteral("rust-analyzer offers the HashMap auto-import completion"));
    if (hasImportCompletion())
    {
        SuCompletionItem importItem;
        for (const SuCompletionItem& item : std::as_const(completions))
        {
            if (item.label.contains(QStringLiteral("HashMap")))
            {
                importItem = item;
                break;
            }
        }
        check(!importItem.payload.isEmpty(), QStringLiteral("the auto-import item carries its resolve payload"));
        resolvedCompletion = {};
        completionResolveEvents = 0;
        check(service->requestCompletionResolve(mainPath, importItem) != 0,
              QStringLiteral("the auto-import item is resolved"));
        check(waitFor(
                  [&completionResolveEvents]()
        {
            return completionResolveEvents > 0;
        }, 20000),
              QStringLiteral("the resolved auto-import arrives"));
        bool hasUseEdit = false;
        for (const SuTextEdit& edit : std::as_const(resolvedCompletion.additionalTextEdits))
        {
            hasUseEdit = hasUseEdit || edit.replacement.contains(QStringLiteral("use std::collections::HashMap"));
        }
        check(hasUseEdit, QStringLiteral("the resolved auto-import carries the use edit"));
    }

    service->didClose(mainPath);
    service->didClose(brokenPath);
    SuServices::shutdown();

    return failures == 0 ? 0 : 1;
}
