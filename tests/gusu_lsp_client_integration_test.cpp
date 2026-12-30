// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The clangd service against the deterministic fake language server: handshake, full-text
// sync, diagnostics into Problems, version gating, hover/definition/symbols/completion and
// references requests, pending-request rejection and shutdown.

#include "TestPluginPaths.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuLspConversions.h"
#include "SuProblemManager.h"
#include "SuSearchResultApplier.h"
#include "SuSearchTypes.h"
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-lsp-client-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString sourcePath = directory.path() + QStringLiteral("/a.cpp");
    const QString sourceText = QStringLiteral("int main() { error_here; }\n");
    check(writeFile(sourcePath, sourceText.toUtf8()), QStringLiteral("the source fixture is written"));
    check(writeFile(directory.path() + QStringLiteral("/.clangd"), QByteArray { "CompileFlags:\n  Add: []\n" }),
          QStringLiteral("the .clangd marker is written"));

    const QString transcriptPath = directory.path() + QStringLiteral("/transcript.txt");
    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/lsp/clangd/executable"), QStringLiteral(GUSU_FAKE_LSP));
        settings.setValue(QStringLiteral("gusu/lsp/clangd/extraArguments"),
                          QStringList { QStringLiteral("--transcript=%1").arg(transcriptPath),
                                        QStringLiteral("--hover-content-modified=first") });
        settings.setValue(QStringLiteral("gusu/lsp/clangd/fallbackStyle"), QStringLiteral("Google"));
        settings.setValue(QStringLiteral("gusu/editor/tabWidth"), 7);
        settings.setValue(QStringLiteral("gusu/editor/insertSpaces"), false);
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

    QList<SuDiagnostic> lastDiagnostics;
    QString lastPath;
    int lastVersion = -999;
    int diagnosticsEvents = 0;
    QObject::connect(service, &SuLanguageService::diagnosticsPublished, &app,
                     [&](const QString& path, const QList<SuDiagnostic>& diagnostics, int version)
    {
        lastPath = path;
        lastDiagnostics = diagnostics;
        lastVersion = version;
        ++diagnosticsEvents;
    });

    int hoverEvents = 0;
    SuHover lastHover;
    int definitionEvents = 0;
    QList<SuLocation> lastLocations;
    int symbolEvents = 0;
    QList<SuDocumentSymbol> lastSymbols;
    int completionEvents = 0;
    QList<SuCompletionItem> lastCompletion;
    int referencesEvents = 0;
    QList<SuLocation> lastReferences;
    int failedEvents = 0;
    quint64 lastFailedToken = 0;
    QObject::connect(service, &SuLanguageService::hoverReady, &app, [&](quint64, const SuHover& hover)
    {
        lastHover = hover;
        ++hoverEvents;
    });
    QObject::connect(service, &SuLanguageService::definitionReady, &app,
                     [&](quint64, const QList<SuLocation>& locations)
    {
        lastLocations = locations;
        ++definitionEvents;
    });
    QObject::connect(service, &SuLanguageService::documentSymbolsReady, &app,
                     [&](quint64, const QList<SuDocumentSymbol>& symbols)
    {
        lastSymbols = symbols;
        ++symbolEvents;
    });
    QObject::connect(service, &SuLanguageService::completionReady, &app,
                     [&](quint64, const QList<SuCompletionItem>& items)
    {
        lastCompletion = items;
        ++completionEvents;
    });
    int completionResolveEvents = 0;
    SuCompletionItem lastResolvedCompletion;
    QObject::connect(service, &SuLanguageService::completionResolved, &app, [&](quint64, const SuCompletionItem& item)
    {
        lastResolvedCompletion = item;
        ++completionResolveEvents;
    });
    QObject::connect(service, &SuLanguageService::referencesReady, &app,
                     [&](quint64, const QList<SuLocation>& locations)
    {
        lastReferences = locations;
        ++referencesEvents;
    });
    int typeHierarchyEvents = 0;
    SuTypeHierarchyItem lastTypeHierarchy;
    int supertypesEvents = 0;
    QList<SuTypeHierarchyItem> lastSupertypes;
    int subtypesEvents = 0;
    QList<SuTypeHierarchyItem> lastSubtypes;
    QObject::connect(service, &SuLanguageService::typeHierarchyReady, &app,
                     [&](quint64, const SuTypeHierarchyItem& item)
    {
        lastTypeHierarchy = item;
        ++typeHierarchyEvents;
    });
    QObject::connect(service, &SuLanguageService::supertypesReady, &app,
                     [&](quint64, const QList<SuTypeHierarchyItem>& items)
    {
        lastSupertypes = items;
        ++supertypesEvents;
    });
    QObject::connect(service, &SuLanguageService::subtypesReady, &app,
                     [&](quint64, const QList<SuTypeHierarchyItem>& items)
    {
        lastSubtypes = items;
        ++subtypesEvents;
    });
    QObject::connect(service, &SuLanguageService::requestFailed, &app, [&](quint64 token, const QString&)
    {
        lastFailedToken = token;
        ++failedEvents;
    });
    int formattingEvents = 0;
    QObject::connect(service, &SuLanguageService::formattingReady, &app,
                     [&](quint64, const QList<SuTextEdit>&)
    {
        ++formattingEvents;
    });

    service->ensureDocumentOpen(sourcePath, sourceText, 1);
    const bool diagnosticsArrived = waitFor([&]()
    {
        return diagnosticsEvents > 0;
    });
    check(diagnosticsArrived, QStringLiteral("the first diagnostics arrive"));
    if (!diagnosticsArrived)
    {
        QTextStream { stderr } << "server status: " << service->statusText() << '\n'
                               << "--- fake LSP transcript after startup ---\n"
                               << readFile(transcriptPath) << "\n--- end transcript ---\n";
        SuServices::shutdown();
        return 1;
    }
    check(lastPath == sourcePath, QStringLiteral("diagnostics carry the document path"));
    check(lastVersion == 1, QStringLiteral("the first diagnostics carry version 1"));
    check(lastDiagnostics.size() == 1, QStringLiteral("the fake diagnostic is parsed"));
    check(lastDiagnostics.value(0).message == QStringLiteral("fake error"),
          QStringLiteral("the diagnostic message is parsed"));
    check(problemManager->problemsForFile(sourcePath).size() == 1,
          QStringLiteral("the connector writes the diagnostic into Problems"));
    if (!problemManager->problemsForFile(sourcePath).isEmpty())
    {
        const SuProblem problem = problemManager->problemsForFile(sourcePath).first();
        check(problem.source == QStringLiteral("clangd"), QStringLiteral("the Problems source is clangd"));
        check(problem.ownerId == QStringLiteral("clangd/%1").arg(sourcePath),
              QStringLiteral("the Problems owner is per document"));
        check(problem.line == 2 && problem.column == 1, QStringLiteral("the Problems location is one-based"));
    }

    // A navigation-opened external header shares the source document's server session. The
    // fake server logs one "start" line per process, so a second session would be visible.
    QTemporaryDir externalDirectory;
    const QString externalHeader = externalDirectory.path() + QStringLiteral("/vector");
    check(externalDirectory.isValid() && writeFile(externalHeader, QByteArray { "#include <vector>\n" }),
          QStringLiteral("the external header fixture is written"));
    const auto countSessionStarts = [&transcriptPath]()
    {
        return readFile(transcriptPath).count(QStringLiteral("start "));
    };
    const int startsBefore = countSessionStarts();
    service->ensureDocumentOpenForContext(externalHeader, QStringLiteral("#include <vector>\n"), 1, sourcePath);
    const QString externalOpenLine = QStringLiteral("didOpen %1 v1").arg(SuLspConversions::pathToUri(externalHeader));
    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(externalOpenLine);
    }),
          QStringLiteral("the external header is opened in the existing session"));
    check(countSessionStarts() == startsBefore,
          QStringLiteral("the external header does not start a second language session"));
    service->didClose(externalHeader);

    diagnosticsEvents = 0;
    lastVersion = -999;
    service->didChange(sourcePath, QStringLiteral("int main() { return 0; }\n"), 2);
    check(waitFor(
              [&]()
    {
        return lastVersion == 2;
    }),
          QStringLiteral("the changed version publishes"));
    check(lastVersion == 2, QStringLiteral("the changed diagnostics carry version 2"));
    check(lastDiagnostics.isEmpty(), QStringLiteral("the new text has no diagnostics"));
    check(problemManager->problemsForFile(sourcePath).isEmpty(),
          QStringLiteral("the connector clears the old Problems record"));

    const SuTextPosition requestPosition { 0, 4 };
    const quint64 hoverToken = service->requestHover(sourcePath, requestPosition);
    check(hoverToken != 0, QStringLiteral("a hover request gets a service token"));
    check(waitFor(
              [&]()
    {
        return hoverEvents > 0;
    }),
          QStringLiteral("the hover answer arrives"));
    check(lastHover.markdown && lastHover.text.contains(QStringLiteral("main")),
          QStringLiteral("the hover answer is parsed"));

    // The fake server rejects the first hover with LSP ContentModified (-32801). The service
    // must retry it instead of reporting requestFailed.
    const QString hoverTranscript = readFile(transcriptPath);
    check(hoverTranscript.contains(QStringLiteral("hover-content-modified")),
          QStringLiteral("the server returned ContentModified for the first hover"));
    check(failedEvents == 0, QStringLiteral("a ContentModified hover is retried, not failed"));
    check(hoverTranscript.count(QStringLiteral("hover ")) == 1,
          QStringLiteral("the hover is sent again after ContentModified"));

    const quint64 definitionToken = service->requestDefinition(sourcePath, requestPosition);
    check(definitionToken != 0, QStringLiteral("a definition request gets a service token"));
    check(waitFor(
              [&]()
    {
        return definitionEvents > 0;
    }),
          QStringLiteral("the definition answer arrives"));
    check(lastLocations.size() == 1 && lastLocations.first().path == sourcePath,
          QStringLiteral("the definition location is parsed"));

    const quint64 symbolsToken = service->requestDocumentSymbols(sourcePath);
    check(symbolsToken != 0, QStringLiteral("a document-symbol request gets a service token"));
    check(waitFor(
              [&]()
    {
        return symbolEvents > 0;
    }),
          QStringLiteral("the document-symbol answer arrives"));
    check(lastSymbols.size() == 1 && lastSymbols.first().name == QStringLiteral("main") &&
              lastSymbols.first().children.size() == 1,
          QStringLiteral("the document-symbol hierarchy is parsed"));

    const quint64 completionToken = service->requestCompletion(sourcePath, requestPosition);
    check(completionToken != 0, QStringLiteral("a completion request gets a service token"));
    check(waitFor(
              [&]()
    {
        return completionEvents > 0;
    }),
          QStringLiteral("the completion answer arrives"));
    check(lastCompletion.size() == 2 && lastCompletion.first().filterText == QStringLiteral("alpha"),
          QStringLiteral("the completion items are parsed"));

    // Auto-import: the server defers additionalTextEdits to completionItem/resolve, and the
    // service sends the item (including its `data`) back and parses the edits from the answer.
    check(!lastCompletion.first().payload.isEmpty(),
          QStringLiteral("the completion item keeps its server payload for resolve"));
    const quint64 resolveToken = service->requestCompletionResolve(sourcePath, lastCompletion.first());
    check(resolveToken != 0, QStringLiteral("a completion resolve gets a service token"));
    check(waitFor(
              [&]()
    {
        return completionResolveEvents > 0;
    }),
          QStringLiteral("the resolved completion arrives"));
    check(lastResolvedCompletion.label == QStringLiteral("alpha"), QStringLiteral("the resolved item keeps its label"));
    check(lastResolvedCompletion.additionalTextEdits.size() == 1 &&
              lastResolvedCompletion.additionalTextEdits.first().replacement == QStringLiteral("use fake;\n\n"),
          QStringLiteral("the additionalTextEdits of the resolve answer are parsed"));
    check(readFile(transcriptPath).contains(QStringLiteral("completionResolve")),
          QStringLiteral("the server receives completionItem/resolve"));

    const quint64 formattingToken = service->requestFormatting(sourcePath);
    check(formattingToken != 0, QStringLiteral("a formatting request gets a service token"));
    check(waitFor(
              [&]()
    {
        return formattingEvents > 0;
    }),
          QStringLiteral("the formatting answer arrives"));
    check(readFile(transcriptPath).contains(
              QStringLiteral("textDocument/formatting tabSize=7 insertSpaces=0")),
          QStringLiteral("formatting options follow the editor tab settings"));

    const quint64 referencesToken = service->requestReferences(sourcePath, requestPosition, true);
    check(referencesToken != 0, QStringLiteral("a references request gets a service token"));
    check(waitFor(
              [&]()
    {
        return referencesEvents > 0;
    }),
          QStringLiteral("the references answer arrives"));
    check(lastReferences.size() == 2, QStringLiteral("the references answer is parsed"));
    check(lastReferences.value(0).path == sourcePath, QStringLiteral("the first reference is the open file"));
    check(lastReferences.value(1).path.endsWith(QStringLiteral("/b.cpp")),
          QStringLiteral("the second reference is in another file"));

    referencesEvents = 0;
    lastReferences.clear();
    check(service->requestReferences(sourcePath, SuTextPosition { 1, 0 }, false) != 0,
          QStringLiteral("a null-answer references request gets a token"));
    check(waitFor(
              [&]()
    {
        return referencesEvents > 0;
    }),
          QStringLiteral("the null references answer arrives"));
    check(lastReferences.isEmpty(), QStringLiteral("a null answer is an empty location list"));

    referencesEvents = 0;
    check(service->requestReferences(sourcePath, SuTextPosition { 2, 0 }, true) != 0,
          QStringLiteral("an empty references request gets a token"));
    check(waitFor(
              [&]()
    {
        return referencesEvents > 0;
    }),
          QStringLiteral("the empty references answer arrives"));
    check(lastReferences.isEmpty(), QStringLiteral("an empty array is an empty location list"));

    const quint64 hierarchyToken = service->requestTypeHierarchy(sourcePath, requestPosition);
    check(hierarchyToken != 0, QStringLiteral("a type-hierarchy prepare request gets a service token"));
    check(waitFor(
              [&]()
    {
        return typeHierarchyEvents > 0;
    }),
          QStringLiteral("the prepareTypeHierarchy answer arrives"));
    check(lastTypeHierarchy.name == QStringLiteral("Derived") && lastTypeHierarchy.kind == 5 &&
              lastTypeHierarchy.path == sourcePath && lastTypeHierarchy.data.toObject().value(QStringLiteral("id")) ==
                  QStringLiteral("derived"),
          QStringLiteral("the type-hierarchy root keeps its name, kind, path and opaque data"));

    const quint64 superToken = service->requestSupertypes(sourcePath, lastTypeHierarchy);
    check(superToken != 0, QStringLiteral("a supertypes request gets a service token"));
    check(waitFor(
              [&]()
    {
        return supertypesEvents > 0;
    }),
          QStringLiteral("the supertypes answer arrives"));
    check(lastSupertypes.size() == 1 && lastSupertypes.first().name == QStringLiteral("Base") &&
              lastSupertypes.first().detail == QStringLiteral("class Base"),
          QStringLiteral("the supertype answer is parsed"));

    const quint64 subToken = service->requestSubtypes(sourcePath, lastTypeHierarchy);
    check(subToken != 0, QStringLiteral("a subtypes request gets a service token"));
    check(waitFor(
              [&]()
    {
        return subtypesEvents > 0;
    }),
          QStringLiteral("the subtypes answer arrives"));
    check(lastSubtypes.size() == 1 && lastSubtypes.first().name == QStringLiteral("Child"),
          QStringLiteral("the subtype answer is parsed"));

    // A closed file whose bytes were rewritten by Search/Rename is outside textDocument sync;
    // the shared LSP service must tell the server about it so its background index invalidates
    // the stale symbol instead of keeping the old name.
    const QString changedPath = directory.path() + QStringLiteral("/changed.cpp");
    check(writeFile(changedPath, QByteArray { "alpha\n" }), QStringLiteral("the watched-file fixture is written"));
    SuSearchMatch changedMatch;
    changedMatch.path = changedPath;
    changedMatch.range = { { 0, 0 }, { 0, 5 } };
    changedMatch.lineText = QStringLiteral("alpha");
    const SuSearchApplyResult applied =
        SuSearchResultApplier::apply({ changedMatch }, QStringLiteral("beta"), true);
    check(!applied.aborted && applied.changedFilesOnDisk == QStringList { changedPath },
          QStringLiteral("a closed-file rename records the written path"));
    referencesEvents = 0;
    lastReferences.clear();
    const quint64 queuedReferencesToken = service->requestReferences(sourcePath, SuTextPosition { 0, 4 }, true);
    check(queuedReferencesToken != 0, QStringLiteral("a references request after the rename gets a token"));
    check(referencesEvents == 0, QStringLiteral("a references request waits for the closed-file refresh"));
    check(waitFor(
              [&]()
    {
        return referencesEvents > 0;
    }),
          QStringLiteral("the queued references answer arrives after the refresh"));
    const QString watchedLine =
        QStringLiteral("didChangeWatchedFiles %1 type2").arg(SuLspConversions::pathToUri(changedPath));
    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(watchedLine);
    }),
          QStringLiteral("the server receives workspace/didChangeWatchedFiles for the written file"));
    const QString changedUri = SuLspConversions::pathToUri(changedPath);
    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(QStringLiteral("documentSymbol %1").arg(changedUri));
    }),
          QStringLiteral("the changed closed file is reopened with a documentSymbol barrier"));
    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(QStringLiteral("didClose %1").arg(changedUri));
    }),
          QStringLiteral("the refresh document is closed again"));

    failedEvents = 0;
    const quint64 failingReferencesToken = service->requestReferences(sourcePath, SuTextPosition { 3, 0 }, true);
    check(failingReferencesToken != 0, QStringLiteral("the failing references request gets a token"));
    check(waitFor(
              [&]()
    {
        return failedEvents > 0;
    }),
          QStringLiteral("a references error fails the request"));
    check(lastFailedToken == failingReferencesToken, QStringLiteral("the failed token is the references token"));

    service->didSave(sourcePath);

    // Closing the document rejects the request that is still in flight instead of leaving the
    // caller waiting for an answer that no longer applies.
    const quint64 doomedToken = service->requestHover(sourcePath, requestPosition);
    check(doomedToken != 0, QStringLiteral("the doomed request gets a token"));
    service->didClose(sourcePath);
    check(service->requestReferences(sourcePath, requestPosition, true) == 0,
          QStringLiteral("a closed document schedules no references request"));
    check(waitFor(
              [&]()
    {
        return failedEvents > 0;
    }),
          QStringLiteral("closing the document fails its pending request"));
    check(lastFailedToken == doomedToken, QStringLiteral("the failed token is the pending one"));

    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(QStringLiteral("didClose"));
    }),
          QStringLiteral("the server receives didClose"));
    check(waitFor(
              [&]()
    {
        return readFile(transcriptPath).contains(QStringLiteral("exit"));
    }),
          QStringLiteral("the server exits through shutdown/exit"));

    const QString transcript = readFile(transcriptPath);
    check(transcript.contains(QStringLiteral("initialize")), QStringLiteral("the handshake happened"));
    check(transcript.contains(QStringLiteral("didOpen")), QStringLiteral("didOpen happened"));
    check(transcript.contains(QStringLiteral("didChange")), QStringLiteral("didChange happened"));
    check(transcript.contains(QStringLiteral("didSave")), QStringLiteral("didSave happened"));
    check(transcript.contains(QStringLiteral("shutdown")), QStringLiteral("shutdown was requested"));
    check(transcript.contains(QStringLiteral("arg --background-index=1")),
          QStringLiteral("the background index is on by default"));
    check(transcript.contains(QStringLiteral("arg --fallback-style=Google")),
          QStringLiteral("the configured clang-format fallback style reaches clangd"));
    const QString uri = SuLspConversions::pathToUri(sourcePath);
    check(transcript.contains(QStringLiteral("references %1 0 4 1").arg(uri)),
          QStringLiteral("the references request carries the position and includeDeclaration"));
    check(transcript.contains(QStringLiteral("references %1 1 0 0").arg(uri)),
          QStringLiteral("includeDeclaration=false reaches the server"));
    check(transcript.contains(QStringLiteral("prepareTypeHierarchy %1 0 4").arg(uri)),
          QStringLiteral("the prepareTypeHierarchy request carries the document position"));
    check(transcript.contains(QStringLiteral("typeHierarchy/supertypes Derived")) &&
              transcript.contains(QStringLiteral("typeHierarchy/subtypes Derived")),
          QStringLiteral("the hierarchy item travels back to the server in both directions"));

    if (failures != 0)
    {
        QTextStream { stdout } << "--- transcript ---\n" << readFile(transcriptPath) << "--- end ---\n";
    }

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
