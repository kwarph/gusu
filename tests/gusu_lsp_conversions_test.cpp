// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// LSP URI/position/diagnostic conversions and the diagnostic-to-Problem mapping.

#include "SuLspConversions.h"
#include "SuLspProblems.h"

#include <QApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextDocument>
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

QJsonObject objectFrom(const char* json)
{
    return QJsonDocument::fromJson(QByteArray { json }).object();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    const QString path = QDir::temp().filePath(QStringLiteral("a directory/file name.cpp"));
    const QString uri = SuLspConversions::pathToUri(path);
    check(uri.startsWith(QStringLiteral("file://")), QStringLiteral("a local path becomes a file URI"));
    check(!uri.contains(QLatin1Char { ' ' }), QStringLiteral("the URI is percent-encoded"));
    check(SuLspConversions::uriToPath(uri) == path, QStringLiteral("the URI round-trips to the path"));
    check(SuLspConversions::uriToPath(QStringLiteral("untitled:Untitled-1")).isEmpty(),
          QStringLiteral("a non-file URI has no path"));

    const QJsonObject position = objectFrom(R"({"line": 4, "character": 2})");
    const SuTextPosition textPosition = SuLspConversions::positionFromJson(position);
    check(textPosition.line == 4 && textPosition.character == 2,
          QStringLiteral("positions keep the protocol's zero-based coordinates"));

    const QJsonObject rangeObject = objectFrom(R"({"start":{"line":1,"character":2},"end":{"line":3,"character":4}})");
    const SuRange range = SuLspConversions::rangeFromJson(rangeObject);
    check(range.start.line == 1 && range.start.character == 2 && range.end.line == 3 && range.end.character == 4,
          QStringLiteral("ranges convert from JSON"));

    const QJsonArray diagnosticsJson = QJsonDocument::fromJson(R"([
        {"range":{"start":{"line":1,"character":2},"end":{"line":1,"character":5}},
         "severity":1,"message":"boom","source":"fake","code":"E1"},
        {"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":1}},
         "severity":4,"message":"hint","code":7}
    ])")
                                           .array();

    const QList<SuDiagnostic> diagnostics = SuLspConversions::diagnosticsFromJson(diagnosticsJson);
    check(diagnostics.size() == 2, QStringLiteral("all diagnostics convert"));
    check(diagnostics.value(0).severity == SuDiagnosticSeverity::Error, QStringLiteral("severity 1 is Error"));
    check(diagnostics.value(0).message == QStringLiteral("boom"), QStringLiteral("the message is kept"));
    check(diagnostics.value(0).code == QStringLiteral("E1"), QStringLiteral("a string code is kept"));
    check(diagnostics.value(1).severity == SuDiagnosticSeverity::Hint, QStringLiteral("severity 4 is Hint"));
    check(diagnostics.value(1).code == QStringLiteral("7"), QStringLiteral("a numeric code is rendered"));

    const QJsonArray missingSeverity = QJsonDocument::fromJson(R"([
        {"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},"message":"x"}
    ])")
                                           .array();
    check(SuLspConversions::diagnosticsFromJson(missingSeverity).value(0).severity == SuDiagnosticSeverity::Information,
          QStringLiteral("a missing severity defaults to Information"));

    QTextDocument document;
    document.setPlainText(QStringLiteral("int main()\n{\n}\n"));
    const SuTextPosition documentStart = SuLspConversions::textPosition(&document, 0);
    check(documentStart.line == 0 && documentStart.character == 0,
          QStringLiteral("a document offset converts to line/column"));
    const SuTextPosition documentSecondLine = SuLspConversions::textPosition(&document, 11);
    check(documentSecondLine.line == 1 && documentSecondLine.character == 0,
          QStringLiteral("a newline offset starts the next line"));

    const QJsonValue locationsJson = QJsonDocument::fromJson(R"json([
        {"uri":"file:///tmp/a.cpp","range":{"start":{"line":1,"character":2},"end":{"line":1,"character":4}}},
        {"targetUri":"file:///tmp/b.cpp",
         "targetRange":{"start":{"line":3,"character":0},"end":{"line":3,"character":1}},
         "targetSelectionRange":{"start":{"line":4,"character":0},"end":{"line":4,"character":1}}},
        {"uri":"untitled:Untitled-1","range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}}},
        null
    ])json")
                                         .array();
    const QList<SuLocation> locations = SuLspConversions::locationsFromJson(locationsJson);
    check(locations.size() == 2, QStringLiteral("file locations and location links convert; non-file URIs drop"));
    check(locations.value(0).path == QStringLiteral("/tmp/a.cpp"), QStringLiteral("a Location keeps its path"));
    check(locations.value(1).path == QStringLiteral("/tmp/b.cpp") && locations.value(1).range.start.line == 4,
          QStringLiteral("a LocationLink uses its selection range"));

    const QList<SuLocation> singleLocation =
        SuLspConversions::locationsFromJson(QJsonDocument::fromJson(R"json({"uri":"file:///tmp/single.cpp",
            "range":{"start":{"line":2,"character":1},"end":{"line":2,"character":3}}})json")
                                                .object());
    check(singleLocation.size() == 1 && singleLocation.first().path == QStringLiteral("/tmp/single.cpp"),
          QStringLiteral("a single Location object converts"));
    check(SuLspConversions::locationsFromJson(QJsonValue { QJsonValue::Null }).isEmpty(),
          QStringLiteral("a bare null answer is an empty location list"));

    const QJsonValue highlightsJson = QJsonDocument::fromJson(R"json([
        {"range":{"start":{"line":0,"character":4},"end":{"line":0,"character":10}},"kind":2},
        {"range":{"start":{"line":1,"character":4},"end":{"line":1,"character":10}},"kind":3},
        {"range":{"start":{"line":2,"character":4},"end":{"line":2,"character":10}}},
        null
    ])json")
                                          .array();
    const QList<SuDocumentHighlight> highlights = SuLspConversions::documentHighlightsFromJson(highlightsJson);
    check(highlights.size() == 3, QStringLiteral("document highlights convert and drop malformed entries"));
    check(highlights.value(0).kind == SuDocumentHighlightKind::Read &&
              highlights.value(1).kind == SuDocumentHighlightKind::Write &&
              highlights.value(2).kind == SuDocumentHighlightKind::Text,
          QStringLiteral("read, write and the default text kind convert"));
    check(highlights.value(0).range.start.line == 0 && highlights.value(0).range.end.character == 10,
          QStringLiteral("a document highlight keeps its range"));
    check(SuLspConversions::documentHighlightsFromJson(QJsonValue { QJsonValue::Null }).isEmpty(),
          QStringLiteral("a null highlight answer is an empty list"));

    const QJsonValue hoverJson = QJsonDocument::fromJson(R"json({
        "contents":{"kind":"markdown","value":"**int** main()"},
        "range":{"start":{"line":0,"character":0},"end":{"line":0,"character":3}}
    })json")
                                     .object();
    const SuHover hover = SuLspConversions::hoverFromJson(hoverJson);
    check(hover.markdown && hover.text.contains(QStringLiteral("main")),
          QStringLiteral("markdown hover contents are parsed"));
    check(hover.range.start.line == 0 && hover.range.end.character == 3, QStringLiteral("the hover range is parsed"));

    const QJsonValue completionJson = QJsonDocument::fromJson(R"json({"items":[
        {"label":" alpha ","detail":"int","insertText":"alpha","filterText":"alpha","kind":6},
        {"label":"beta()","textEdit":{"newText":"beta"},"kind":2},
        {"label":"gamma","insertText":"gamma(${1:int a}, ${2:const char* b})$0",
         "insertTextFormat":2,"kind":3},
        {"label":"delta","insertText":"delta","kind":22,
         "additionalTextEdits":[
            {"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},
             "newText":"use foo::delta;\n\n"}],
         "data":{"imports":[{"full_import_path":"foo::delta"}]}}
    ]})json")
                                          .object();
    const QList<SuCompletionItem> completion = SuLspConversions::completionItemsFromJson(completionJson);
    check(completion.size() == 4, QStringLiteral("a CompletionList converts"));
    check(completion.value(0).label == QStringLiteral("alpha") &&
              completion.value(0).filterText == QStringLiteral("alpha"),
          QStringLiteral("a completion label and filter text are trimmed"));
    check(completion.value(1).insertText == QStringLiteral("beta"),
          QStringLiteral("a completion textEdit is used for insertion"));
    check(completion.value(2).insertText == QStringLiteral("gamma(int a, const char* b)"),
          QStringLiteral("a snippet completion expands its parameter placeholders"));
    check(completion.value(2).cursorOffset == completion.value(2).insertText.size(),
          QStringLiteral("the snippet's final tab stop becomes the caret offset"));
    check(completion.value(3).additionalTextEdits.size() == 1 &&
              completion.value(3).additionalTextEdits.first().replacement == QStringLiteral("use foo::delta;\n\n"),
          QStringLiteral("a completion's additionalTextEdits are parsed"));
    check(completion.value(3).additionalTextEdits.first().range.start.line == 0 &&
              completion.value(3).additionalTextEdits.first().range.end.character == 0,
          QStringLiteral("an additionalTextEdit keeps its range"));
    check(completion.value(3).payload.value(QStringLiteral("data")).isObject(),
          QStringLiteral("the server's completion item is kept for resolve"));

    const SuCompletionItem resolved = SuLspConversions::completionItemFromJson(
        completionJson.toObject().value(QStringLiteral("items")).toArray().at(3));
    check(resolved.label == QStringLiteral("delta") && resolved.additionalTextEdits.size() == 1,
          QStringLiteral("one completion item converts from a resolve answer"));
    check(SuLspConversions::completionItemFromJson(QJsonValue { QJsonValue::Null }).label.isEmpty(),
          QStringLiteral("a null completion item converts to an empty item"));

    const QJsonValue symbolsJson = QJsonDocument::fromJson(R"json([
        {"name":"main","detail":"int()","kind":12,
         "range":{"start":{"line":0,"character":0},"end":{"line":0,"character":10}},
         "selectionRange":{"start":{"line":0,"character":4},"end":{"line":0,"character":8}},
         "children":[
            {"name":"local","kind":13,
             "range":{"start":{"line":1,"character":4},"end":{"line":1,"character":9}},
             "selectionRange":{"start":{"line":1,"character":4},"end":{"line":1,"character":9}}},
            {"name":"","kind":13,
             "range":{"start":{"line":2,"character":0},"end":{"line":2,"character":0}},
             "selectionRange":{"start":{"line":2,"character":0},"end":{"line":2,"character":0}}}
         ]},
        {"name":"global","kind":12,
         "location":{"uri":"file:///tmp/a.cpp",
                     "range":{"start":{"line":5,"character":0},"end":{"line":5,"character":6}}}}
    ])json")
                                       .array();
    const QList<SuDocumentSymbol> symbols = SuLspConversions::documentSymbolsFromJson(symbolsJson);
    check(symbols.size() == 2, QStringLiteral("hierarchical and flat document symbols convert"));
    check(symbols.value(0).children.size() == 1,
          QStringLiteral("an empty-name leaf is dropped and a named child is kept"));
    check(symbols.value(1).range.start.line == 5, QStringLiteral("a flat SymbolInformation uses its location range"));

    const QJsonValue hierarchyJson = QJsonDocument::fromJson(R"json([
        {"name":"Derived","kind":5,"detail":"class Derived","uri":"file:///tmp/a.cpp",
         "range":{"start":{"line":0,"character":0},"end":{"line":4,"character":1}},
         "selectionRange":{"start":{"line":0,"character":6},"end":{"line":0,"character":13}},
         "data":{"id":"derived","nested":[1,2]}},
        {"name":"","kind":5,"uri":"file:///tmp/empty.cpp",
         "range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},
         "selectionRange":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}}},
        null
    ])json")
                                       .array();
    const QList<SuTypeHierarchyItem> hierarchyItems =
        SuLspConversions::typeHierarchyItemsFromJson(hierarchyJson);
    check(hierarchyItems.size() == 1, QStringLiteral("type hierarchy items convert and empty names drop"));
    const SuTypeHierarchyItem& hierarchyItem = hierarchyItems.first();
    check(hierarchyItem.name == QStringLiteral("Derived") && hierarchyItem.kind == 5 &&
              hierarchyItem.detail == QStringLiteral("class Derived") && hierarchyItem.path == QStringLiteral("/tmp/a.cpp"),
          QStringLiteral("a type hierarchy item keeps its name, kind, detail and path"));
    check(hierarchyItem.range.end.line == 4 && hierarchyItem.selectionRange.start.character == 6,
          QStringLiteral("a type hierarchy item keeps both ranges"));
    const QJsonObject encodedItem = SuLspConversions::typeHierarchyItemToJson(hierarchyItem);
    check(encodedItem.value(QStringLiteral("uri")).toString() == SuLspConversions::pathToUri(hierarchyItem.path) &&
              encodedItem.value(QStringLiteral("data")).toObject().value(QStringLiteral("id")) ==
                  QStringLiteral("derived"),
          QStringLiteral("encoding a type hierarchy item restores the URI, ranges and opaque data"));

    const QJsonValue actionsJson = QJsonDocument::fromJson(R"json([
        {"title":"Add include","kind":"quickfix","isPreferred":true,
         "edit":{"changes":{"file:///tmp/a.cpp":[
             {"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}},
              "newText":"#include <string>\n"}]}}},
        {"title":"Insert semicolon","kind":"quickfix","command":"clangd.applyFix","arguments":[
             {"changes":{"file:///tmp/a.cpp":[
                 {"range":{"start":{"line":2,"character":10},"end":{"line":2,"character":10}},
                  "newText":";"}]}}]}
    ])json")
                                       .array();
    const auto commandHandler = [](const QString& command, const QJsonArray& arguments)
    {
        if (command == QStringLiteral("clangd.applyFix") && !arguments.isEmpty())
        {
            return SuLspConversions::workspaceEditFromJson(arguments.at(0));
        }
        return SuWorkspaceEdit {};
    };
    const QList<SuCodeAction> actions = SuLspConversions::codeActionsFromJson(actionsJson, commandHandler);
    check(actions.size() == 2, QStringLiteral("edits and clangd command actions are kept"));
    check(actions.value(0).title == QStringLiteral("Add include") &&
              actions.value(0).kind == QStringLiteral("quickfix") && actions.value(0).preferred,
          QStringLiteral("a code action title, kind and preferred flag convert"));
    check(actions.value(0).edit.size() == 1 && actions.value(0).edit.value(0).path == QStringLiteral("/tmp/a.cpp"),
          QStringLiteral("a code action workspace edit converts"));
    check(actions.value(1).title == QStringLiteral("Insert semicolon") &&
              actions.value(1).edit.value(0).edits.value(0).replacement == QStringLiteral(";"),
          QStringLiteral("a provider command handler supplies the edit for a Command action"));

    const SuProblem problem = SuLspProblems::fromDiagnostic(QStringLiteral("/tmp/a.cpp"), diagnostics.value(0),
                                                            QStringLiteral("clangd//tmp/a.cpp"),
                                                            QStringLiteral("clangd"), QStringLiteral("project"));
    check(problem.path == QStringLiteral("/tmp/a.cpp"), QStringLiteral("the path is kept"));
    check(problem.line == 2 && problem.column == 3,
          QStringLiteral("zero-based positions become one-based Problems coordinates"));
    check(problem.endLine == 2 && problem.endColumn == 6, QStringLiteral("the end position is converted too"));
    check(problem.severity == SuProblemSeverity::Error, QStringLiteral("the severity maps to Problems"));
    check(problem.ownerId == QStringLiteral("clangd//tmp/a.cpp") && problem.source == QStringLiteral("clangd"),
          QStringLiteral("the caller's owner and source are used"));
    check(problem.projectName == QStringLiteral("project"), QStringLiteral("the project name is kept"));
    check(problem.id.isEmpty(), QStringLiteral("the store generates the id (it stays empty here)"));

    return failures == 0 ? 0 : 1;
}
