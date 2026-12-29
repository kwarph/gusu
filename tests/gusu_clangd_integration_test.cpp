// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional real-clangd integration: diagnostics plus hover, definition, documentSymbol,
// completion and references requests must work with the actual server. The test is skipped
// (exit 77, ctest reports it as skipped) when clangd is not installed.

#include "TestPluginPaths.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuDocument.h"
#include "SuLspEditorSupport.h"
#include "SuPlainTextViewer.h"
#include "SuProblemManager.h"
#include "SuServices.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QMenu>
#include <QTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextStream>
#include <QThread>

#include <QcwPluginLoader.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>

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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-clangd-integration-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString clangd = QStandardPaths::findExecutable(QStringLiteral("clangd"));
    if (clangd.isEmpty())
    {
        QTextStream { stdout } << "skip: clangd is not installed\n";
        return 77;
    }

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString sourcePath = directory.path() + QStringLiteral("/main.cpp");
    const QByteArray source = "int helper(int value) { return value; }\n"
                              "int main() { return helper(undeclared_variable); }\n";
    check(writeFile(sourcePath, source), QStringLiteral("the C++ fixture is written"));

    const QString typoPath = directory.path() + QStringLiteral("/typo.cpp");
    const QString typoHeaderPath = directory.path() + QStringLiteral("/MyClass.h");
    const QByteArray typoSource = "#include \"MyClass.h\"\n"
                                  "int main()\n{\n    MyClas c;\n    return 0;\n}\n";
    check(writeFile(typoHeaderPath, QByteArray { "#pragma once\nclass MyClass {};\n" }),
          QStringLiteral("the typo header is written"));
    check(writeFile(typoPath, typoSource), QStringLiteral("the typo fixture is written"));

    const QString fixPath = directory.path() + QStringLiteral("/fix.cpp");
    const QByteArray fixSource = "int main() {\n    int x = 1\n    return x;\n}\n";
    check(writeFile(fixPath, fixSource), QStringLiteral("the code-action fixture is written"));

    const QString highlightPath = directory.path() + QStringLiteral("/highlights.cpp");
    const QByteArray highlightSource = "int helper(int value) { return value; }\n"
                                       "// helper in a comment\n"
                                       "const char* text = \"helper\";\n"
                                       "int call() { return helper(1); }\n";
    check(writeFile(highlightPath, highlightSource), QStringLiteral("the highlight fixture is written"));

    const QString otherPath = directory.path() + QStringLiteral("/other.cpp");
    const QByteArray other = "int helper(int value);\nint use() { return helper(1); }\n";
    check(writeFile(otherPath, other), QStringLiteral("the second C++ fixture is written"));

    // A header/source pair whose source is never opened in this test: Rename is built on the
    // references answer, so the service must include the companion even without the
    // background index (disabled below).
    const QString pairHeaderPath = directory.path() + QStringLiteral("/Pair.h");
    const QString pairSourcePath = directory.path() + QStringLiteral("/Pair.cpp");
    const QByteArray pairHeader = "#pragma once\nclass Pair\n{\npublic:\n    void run();\n};\n";
    const QByteArray pairSource =
        "#include \"Pair.h\"\nvoid Pair::run() {}\nint call() { Pair p; p.run(); return 0; }\n";
    check(writeFile(pairHeaderPath, pairHeader), QStringLiteral("the pair header is written"));
    check(writeFile(pairSourcePath, pairSource), QStringLiteral("the pair source is written"));

    QJsonObject command;
    command.insert(QStringLiteral("directory"), directory.path());
    command.insert(QStringLiteral("command"), QStringLiteral("/usr/bin/c++ -std=c++17 -c main.cpp"));
    command.insert(QStringLiteral("file"), QStringLiteral("main.cpp"));

    QJsonObject typoCommand;
    typoCommand.insert(QStringLiteral("directory"), directory.path());
    typoCommand.insert(QStringLiteral("command"),
                       QStringLiteral("/usr/bin/c++ -std=c++17 -I%1 -c typo.cpp").arg(directory.path()));
    typoCommand.insert(QStringLiteral("file"), QStringLiteral("typo.cpp"));

    QJsonObject otherCommand;
    otherCommand.insert(QStringLiteral("directory"), directory.path());
    otherCommand.insert(QStringLiteral("command"), QStringLiteral("/usr/bin/c++ -std=c++17 -c other.cpp"));
    otherCommand.insert(QStringLiteral("file"), QStringLiteral("other.cpp"));

    QJsonObject highlightCommand;
    highlightCommand.insert(QStringLiteral("directory"), directory.path());
    highlightCommand.insert(QStringLiteral("command"), QStringLiteral("/usr/bin/c++ -std=c++17 -c highlights.cpp"));
    highlightCommand.insert(QStringLiteral("file"), QStringLiteral("highlights.cpp"));

    QJsonObject pairCommand;
    pairCommand.insert(QStringLiteral("directory"), directory.path());
    pairCommand.insert(QStringLiteral("command"),
                       QStringLiteral("/usr/bin/c++ -std=c++17 -I%1 -c Pair.cpp").arg(directory.path()));
    pairCommand.insert(QStringLiteral("file"), QStringLiteral("Pair.cpp"));
    const QByteArray database =
        QJsonDocument { QJsonArray { command, typoCommand, otherCommand, highlightCommand, pairCommand } }.toJson(
            QJsonDocument::Compact);
    check(writeFile(directory.path() + QStringLiteral("/compile_commands.json"), database),
          QStringLiteral("the compile database is written"));

    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/lsp/clangd/executable"), clangd);
        // The companion test must not be able to pass through a warmed background index.
        settings.setValue(QStringLiteral("gusu/lsp/clangd/backgroundIndex"), false);
        settings.setValue(QStringLiteral("gusu/lsp/clangd/fallbackStyle"), QStringLiteral("Google"));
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

    problemManager->clearAll();

    QList<SuDiagnostic> diagnostics;
    QString diagnosticsPath;
    QObject::connect(service, &SuLanguageService::diagnosticsPublished, &app,
                     [&](const QString& path, const QList<SuDiagnostic>& items, int)
    {
        if (path == sourcePath)
        {
            diagnosticsPath = path;
            diagnostics = items;
        }
    });

    service->ensureDocumentOpen(sourcePath, QString::fromUtf8(source), 1);
    // Both files are open, so the cross-file reference does not depend on the background index
    // finishing; the index policy itself is covered by the fake-server argument assertion.
    service->ensureDocumentOpen(otherPath, QString::fromUtf8(other), 1);
    service->ensureDocumentOpen(highlightPath, QString::fromUtf8(highlightSource), 1);
    service->ensureDocumentOpen(fixPath, QString::fromUtf8(fixSource), 1);
    service->ensureDocumentOpen(typoPath, QString::fromUtf8(typoSource), 1);
    // Only the header is opened; Pair.cpp is reached through the rename/references companion.
    service->ensureDocumentOpen(pairHeaderPath, QString::fromUtf8(pairHeader), 1);
    const bool received = waitFor([&]()
    {
        return !diagnostics.isEmpty();
    }, 30000);
    check(received, QStringLiteral("real clangd publishes a diagnostic"));
    if (received)
    {
        check(diagnosticsPath == sourcePath, QStringLiteral("the diagnostic belongs to the open file"));
        check(problemManager->problemsForFile(sourcePath).size() >= 1,
              QStringLiteral("the diagnostic reaches the Problems store"));
    }

    int hoverEvents = 0;
    SuHover hover;
    int definitionEvents = 0;
    QList<SuLocation> locations;
    int symbolEvents = 0;
    QList<SuDocumentSymbol> symbols;
    int completionEvents = 0;
    QList<SuCompletionItem> completion;
    int referencesEvents = 0;
    QList<SuLocation> references;
    int renameEvents = 0;
    SuWorkspaceEdit renameEdit;
    int formattingEvents = 0;
    QList<SuTextEdit> formattingEdits;
    QObject::connect(service, &SuLanguageService::hoverReady, &app, [&](quint64, const SuHover& value)
    {
        hover = value;
        ++hoverEvents;
    });
    QObject::connect(service, &SuLanguageService::definitionReady, &app, [&](quint64, const QList<SuLocation>& value)
    {
        locations = value;
        ++definitionEvents;
    });
    QObject::connect(service, &SuLanguageService::documentSymbolsReady, &app,
                     [&](quint64, const QList<SuDocumentSymbol>& value)
    {
        symbols = value;
        ++symbolEvents;
    });
    QObject::connect(service, &SuLanguageService::completionReady, &app,
                     [&](quint64, const QList<SuCompletionItem>& value)
    {
        completion = value;
        ++completionEvents;
    });
    QObject::connect(service, &SuLanguageService::referencesReady, &app, [&](quint64, const QList<SuLocation>& value)
    {
        references = value;
        ++referencesEvents;
    });
    QObject::connect(service, &SuLanguageService::renameReady, &app, [&](quint64, const SuWorkspaceEdit& value)
    {
        renameEdit = value;
        ++renameEvents;
    });
    QObject::connect(service, &SuLanguageService::formattingReady, &app, [&](quint64, const QList<SuTextEdit>& value)
    {
        formattingEdits = value;
        ++formattingEvents;
    });
    int codeActionEvents = 0;
    QList<SuCodeAction> codeActions;
    QObject::connect(service, &SuLanguageService::codeActionsReady, &app, [&](quint64, const QList<SuCodeAction>& value)
    {
        codeActions = value;
        ++codeActionEvents;
    });

    const quint64 hoverToken = service->requestHover(sourcePath, SuTextPosition { 0, 4 });
    check(hoverToken != 0, QStringLiteral("real clangd accepts a hover request"));
    check(waitFor(
              [&]()
    {
        return hoverEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers hover"));
    check(!hover.text.isEmpty(), QStringLiteral("the hover answer has text"));

    const quint64 definitionToken = service->requestDefinition(sourcePath, SuTextPosition { 1, 20 });
    check(definitionToken != 0, QStringLiteral("real clangd accepts a definition request"));
    check(waitFor(
              [&]()
    {
        return definitionEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers definition"));
    check(!locations.isEmpty() && locations.first().path == sourcePath,
          QStringLiteral("the definition points at the fixture"));

    const quint64 symbolsToken = service->requestDocumentSymbols(sourcePath);
    check(symbolsToken != 0, QStringLiteral("real clangd accepts a document-symbol request"));
    check(waitFor(
              [&]()
    {
        return symbolEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers document symbols"));
    bool sawHelper = false;
    for (const SuDocumentSymbol& symbol : symbols)
    {
        sawHelper = sawHelper || symbol.name == QStringLiteral("helper");
    }
    check(sawHelper, QStringLiteral("the document symbols include helper"));

    const quint64 completionToken = service->requestCompletion(sourcePath, SuTextPosition { 1, 20 });
    check(completionToken != 0, QStringLiteral("real clangd accepts a completion request"));
    check(waitFor(
              [&]()
    {
        return completionEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers completion"));
    check(!completion.isEmpty(), QStringLiteral("the completion answer has items"));

    // `helper` is defined in main.cpp and used in other.cpp; both files are open.
    // A documentSymbol is the same barrier the service uses for a temporary companion: it
    // makes other.cpp part of clangd's dynamic index before the cross-file query.
    const int otherSymbolEventsBefore = symbolEvents;
    const quint64 otherSymbolsToken = service->requestDocumentSymbols(otherPath);
    check(otherSymbolsToken != 0, QStringLiteral("real clangd accepts document symbols for the other file"));
    check(waitFor(
              [&]()
    {
        return symbolEvents > otherSymbolEventsBefore;
    }, 30000),
          QStringLiteral("real clangd finishes parsing the other file"));
    const quint64 referencesToken = service->requestReferences(sourcePath, SuTextPosition { 0, 4 }, true);
    check(referencesToken != 0, QStringLiteral("real clangd accepts a references request"));
    check(waitFor(
              [&]()
    {
        return referencesEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers references"));
    bool sawSource = false;
    bool sawOther = false;
    for (const SuLocation& location : references)
    {
        sawSource = sawSource || location.path == sourcePath;
        sawOther = sawOther || location.path == otherPath;
    }
    check(sawSource, QStringLiteral("the references include the definition"));
    check(sawOther, QStringLiteral("the references include the other file"));

    // Semantic occurrences: documentHighlight is file-local and ignores the comment/string
    // copies of the same word.
    int highlightEvents = 0;
    QList<SuDocumentHighlight> highlights;
    QObject::connect(service, &SuLanguageService::documentHighlightsReady, &app,
                     [&](quint64, const QList<SuDocumentHighlight>& value)
    {
        highlights = value;
        ++highlightEvents;
    });
    const quint64 highlightToken = service->requestDocumentHighlights(highlightPath, SuTextPosition { 0, 4 });
    check(highlightToken != 0, QStringLiteral("real clangd accepts a document-highlight request"));
    check(waitFor(
              [&]()
    {
        return highlightEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers document highlights"));
    check(highlights.size() == 2,
          QStringLiteral("the semantic occurrences exclude the comment and string copies: %1").arg(highlights.size()));
    const QStringList highlightLines = QString::fromUtf8(highlightSource).split(QLatin1Char { '\n' });
    for (const SuDocumentHighlight& highlight : highlights)
    {
        const int line = highlight.range.start.line;
        const int start = highlight.range.start.character;
        const int end = highlight.range.end.character;
        if (line < 0 || line >= highlightLines.size() || start < 0 || end <= start)
        {
            continue;
        }
        check(highlightLines.at(line).mid(start, end - start) == QStringLiteral("helper"),
              QStringLiteral("every semantic occurrence is the symbol, not its neighbouring text"));
    }
    // Rename in a header must find the source that uses the member even though the source is
    // not open and background indexing is off: opening the pair for the query does that.
    QList<SuLocation> pairReferences;
    int pairReferencesEvents = 0;
    quint64 pairReferencesToken = 0;
    QObject::connect(service, &SuLanguageService::referencesReady, &app,
                     [&](quint64 token, const QList<SuLocation>& value)
    {
        if (token == pairReferencesToken)
        {
            pairReferences = value;
            ++pairReferencesEvents;
        }
    });

    QElapsedTimer pairStart;
    pairStart.start();
    while (pairReferencesToken == 0 && pairStart.elapsed() < 15000)
    {
        pairReferencesToken = service->requestReferences(pairHeaderPath, SuTextPosition { 4, 9 }, true);
        if (pairReferencesToken == 0)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(10);
        }
    }
    check(pairReferencesToken != 0, QStringLiteral("real clangd accepts a references request for the pair"));
    check(waitFor(
              [&]()
    {
        return pairReferencesEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers the pair references"));
    bool sawPairSource = false;
    for (const SuLocation& location : pairReferences)
    {
        sawPairSource = sawPairSource || location.path == pairSourcePath;
    }
    check(sawPairSource, QStringLiteral("the pair source is included without opening it or indexing"));

    const quint64 renameToken =
        service->requestRename(sourcePath, SuTextPosition { 0, 4 }, QStringLiteral("renamedHelper"));
    check(renameToken != 0, QStringLiteral("real clangd accepts a rename request"));
    check(waitFor(
              [&]()
    {
        return renameEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers rename"));
    check(!renameEdit.isEmpty(), QStringLiteral("the rename answer contains file edits"));

    const quint64 formattingToken = service->requestFormatting(sourcePath);
    check(formattingToken != 0, QStringLiteral("real clangd accepts a formatting request"));
    check(waitFor(
              [&]()
    {
        return formattingEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers formatting"));

    // Formatting through the support must apply the returned edits even when a didChange is
    // still inside clangd's debounce window.
    const QString formatPath = directory.path() + QStringLiteral("/format.cpp");
    const QString unformatted = QStringLiteral("int  main( ){return 0;}\n");
    check(writeFile(formatPath, unformatted.toUtf8()), QStringLiteral("the formatting fixture is written"));
    SuDocument formatDocument;
    check(formatDocument.load(formatPath), QStringLiteral("the formatting document loads"));
    SuLspEditorSupport formatSupport { &formatDocument };
    formatSupport.setLanguageService(service);
    formatSupport.documentOpened();
    QTextCursor formatCursor { formatDocument.document() };
    formatCursor.movePosition(QTextCursor::End);
    formatCursor.insertText(QStringLiteral("// pending\n"));
    formatSupport.formatDocument();
    const bool formatted = waitFor([&]()
    {
        return formatDocument.document()->toPlainText() != unformatted + QStringLiteral("// pending\n");
    }, 30000);
    check(formatted, QStringLiteral("formatting applies edits after a pending didChange"));
    check(formatDocument.document()->toPlainText().contains(QStringLiteral("int main")),
          QStringLiteral("the applied formatting keeps the source"));
    formatSupport.documentClosed();

    // The fallback preset must reach clangd for files without a .clang-format.
    const QString fallbackPath = directory.path() + QStringLiteral("/fallback.cpp");
    const QString fallbackSource =
        QStringLiteral("int main() {\n    switch (0) {\n    case 1:\n        return 1;\n    }\n}\n");
    check(writeFile(fallbackPath, fallbackSource.toUtf8()), QStringLiteral("the fallback fixture is written"));
    SuDocument fallbackDocument;
    check(fallbackDocument.load(fallbackPath), QStringLiteral("the fallback document loads"));
    SuLspEditorSupport fallbackSupport { &fallbackDocument };
    fallbackSupport.setLanguageService(service);
    fallbackSupport.documentOpened();
    fallbackSupport.formatDocument();
    check(waitFor(
              [&]()
    {
        return fallbackDocument.document()->toPlainText().contains(QStringLiteral("    case 1:"));
    }, 30000),
          QStringLiteral("the Google fallback indents switch labels"));
    fallbackSupport.documentClosed();

    // A project .clang-format must override the fallback preset.
    check(writeFile(directory.path() + QStringLiteral("/.clang-format"), QByteArray { "BasedOnStyle: GNU\n" }),
          QStringLiteral("the .clang-format file is written"));
    const QString projectPath = directory.path() + QStringLiteral("/project.cpp");
    const QString projectSource = QStringLiteral("int main(){return 0;}\n");
    check(writeFile(projectPath, projectSource.toUtf8()), QStringLiteral("the .clang-format fixture is written"));
    SuDocument projectDocument;
    check(projectDocument.load(projectPath), QStringLiteral("the .clang-format document loads"));
    SuLspEditorSupport projectSupport { &projectDocument };
    projectSupport.setLanguageService(service);
    projectSupport.documentOpened();
    projectSupport.formatDocument();
    check(waitFor(
              [&]()
    {
        return projectDocument.document()->toPlainText().contains(QStringLiteral("main ()\n{\n  return 0;"));
    }, 30000),
          QStringLiteral("the project .clang-format overrides the fallback preset"));
    projectSupport.documentClosed();

    check(waitFor(
              [&]()
    {
        return !problemManager->problemsForFile(typoPath).isEmpty();
    }, 30000),
          QStringLiteral("the typo diagnostic reaches Problems before the action request"));

    const quint64 codeActionsToken = service->requestCodeActions(typoPath, SuRange { { 3, 4 }, { 3, 10 } });
    check(codeActionsToken != 0, QStringLiteral("real clangd accepts a code-action request"));
    check(waitFor(
              [&]()
    {
        return codeActionEvents > 0;
    }, 30000),
          QStringLiteral("real clangd answers code actions"));
    check(!codeActions.isEmpty() && !codeActions.first().edit.isEmpty(),
          QStringLiteral("a typo suggestion becomes an applicable workspace edit"));

    SuDocument typoDocument;
    check(typoDocument.load(typoPath), QStringLiteral("the typo document loads"));
    SuPlainTextViewer typoViewer;
    typoViewer.setDocument(typoDocument.document());
    QTextCursor typoCursor { typoDocument.document()->findBlockByNumber(3) };
    typoCursor.setPosition(typoCursor.position() + 6);
    typoViewer.setTextCursor(typoCursor);
    SuLspEditorSupport typoSupport { &typoDocument, &typoViewer };
    typoSupport.setLanguageService(service);
    typoSupport.documentOpened();

    QString typoMenuTitle;
    // The code-action menu is opened from the async clangd answer, so a single fixed-delay
    // probe races the server (and loses on a loaded machine). Poll until the popup exists;
    // the timer fires inside menu.exec()'s nested event loop and closes it.
    QTimer menuProbe;
    menuProbe.setInterval(25);
    QObject::connect(&menuProbe, &QTimer::timeout, [&]()
    {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu)
        {
            return;
        }
        menuProbe.stop();
        if (!menu->actions().isEmpty())
        {
            typoMenuTitle = menu->actions().first()->text();
        }
        menu->close();
    });
    menuProbe.start();
    typoSupport.showCodeActions();
    const bool popupSeen = waitFor(
        [&]()
        {
            return !typoMenuTitle.isEmpty();
        }, 30000);
    menuProbe.stop();
    check(popupSeen, QStringLiteral("the clangd spelling suggestion reaches the support popup"));
    check(typoMenuTitle.contains(QStringLiteral("change 'MyClas' to 'MyClass'")),
          QStringLiteral("the support popup shows the clangd spelling suggestion"));
    typoSupport.documentClosed();

    // Changing the stored fallback style and restarting live sessions must apply it: the new
    // clangd process reloads the settings, while the open documents keep their current text.
    check(QFile::remove(directory.path() + QStringLiteral("/.clang-format")),
          QStringLiteral("the project .clang-format is removed"));
    auto* clangdPage = preferencesManager->getPage(QStringLiteral("lsp/cpp/clangd"));
    auto* fallbackStyle =
        clangdPage ? clangdPage->findChild<QComboBox*>(QStringLiteral("clangdFallbackStyle")) : nullptr;
    check(fallbackStyle != nullptr, QStringLiteral("the clangd page exposes the fallback style"));
    if (fallbackStyle)
    {
        fallbackStyle->setCurrentText(QStringLiteral("GNU"));
        quint64 readyToken = 0;
        const bool restarted = waitFor([&]()
        {
            if (readyToken != 0)
            {
                return true;
            }
            readyToken = service->requestDocumentSymbols(sourcePath);
            return readyToken != 0;
        }, 30000);
        check(restarted, QStringLiteral("clangd restarts after the settings change"));

        const QString restartedPath = directory.path() + QStringLiteral("/restarted.cpp");
        const QString restartedSource = QStringLiteral("int main(){return 0;}\n");
        check(writeFile(restartedPath, restartedSource.toUtf8()),
              QStringLiteral("the restarted-session fixture is written"));
        SuDocument restartedDocument;
        check(restartedDocument.load(restartedPath), QStringLiteral("the restarted-session document loads"));
        SuLspEditorSupport restartedSupport { &restartedDocument };
        restartedSupport.setLanguageService(service);
        restartedSupport.documentOpened();
        restartedSupport.formatDocument();
        check(waitFor(
                  [&]()
        {
            return restartedDocument.document()->toPlainText().contains(QStringLiteral("main ()\n{\n  return 0;"));
        }, 30000),
              QStringLiteral("the restarted session uses the new fallback style"));
        restartedSupport.documentClosed();
    }

    service->didClose(sourcePath);
    service->didClose(typoPath);
    service->didClose(otherPath);
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
