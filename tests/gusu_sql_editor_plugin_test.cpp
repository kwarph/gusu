// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The SQL editor plugin and its built-in project-local language service: file-type claims,
// syntax/folds, SQL comments, Outline, snapshot highlighting, completion, hover and definition.

#include "SuDocumentSyntax.h"
#include "SuEditor.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFoldingController.h"
#include "SuLanguageService.h"
#include "SuOutlineProxyModel.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return predicate();
}

QColor colorAtText(QTextDocument* document, const QString& text)
{
    if (!document)
    {
        return {};
    }
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int index = block.text().indexOf(text);
        if (index < 0)
        {
            continue;
        }
        const QList<QTextLayout::FormatRange> formats =
            block.layout() ? block.layout()->formats() : QList<QTextLayout::FormatRange> {};
        for (const QTextLayout::FormatRange& range : formats)
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.foreground().color();
            }
        }
        return {};
    }
    return {};
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

SuTextPosition positionOf(const QString& text, const QString& needle, int occurrence = 0)
{
    int index = -1;
    int from = 0;
    for (int count = 0; count <= occurrence; ++count)
    {
        index = text.indexOf(needle, from);
        if (index < 0)
        {
            return {};
        }
        from = index + needle.size();
    }
    int line = 0;
    int lineStart = 0;
    for (int i = 0; i < index; ++i)
    {
        if (text.at(i) == QLatin1Char { '\n' })
        {
            ++line;
            lineStart = i + 1;
        }
    }
    return { line, index - lineStart };
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-sql-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgssqllanguage.so")),
          QStringLiteral("the SQL language service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsqleditor.so")),
          QStringLiteral("the SQL editor plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/schema.sql")) == QStringLiteral("sql"),
          QStringLiteral("*.sql is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/SCHEMA.SQL")) == QStringLiteral("sql"),
          QStringLiteral("the SQL suffix is case-insensitive"));
    check(registry->editorForPath(QStringLiteral("/tmp/schema.sql")) ==
              QString::fromLatin1(SuEditorViewTypes::SqlEditor),
          QStringLiteral("a .sql file maps to the SQL editor"));

    QTemporaryDir directory;
    const QString schemaPath = directory.path() + QStringLiteral("/schema.sql");
    const QString queryPath = directory.path() + QStringLiteral("/query.sql");
    const QString aliasPath = directory.path() + QStringLiteral("/alias.sql");
    const QByteArray schemaContent { "-- schema comment\n"
                                     "CREATE TABLE users (\n"
                                     "  id BIGINT PRIMARY KEY,\n"
                                     "  name TEXT NOT NULL,\n"
                                     "  role TEXT DEFAULT 'member'\n"
                                     ");\n"
                                     "CREATE VIEW active_users AS\n"
                                     "SELECT id, name FROM users;\n" };
    const QByteArray queryContent { "-- query comment\n"
                                    "SELECT name, id\n"
                                    "FROM users\n"
                                    "WHERE id = 1;\n" };
    const QByteArray aliasContent { "SELECT u.name FROM users u;\n" };
    check(writeFile(schemaPath, schemaContent) && writeFile(queryPath, queryContent) &&
              writeFile(aliasPath, aliasContent),
          QStringLiteral("the SQL fixtures are written"));

    auto* languageService = SuServices::get<SuLanguageService>(QStringLiteral("sql"));
    check(languageService != nullptr, QStringLiteral("the SQL language service is registered"));
    if (!languageService)
    {
        return 1;
    }
    check(languageService->isAvailable(), QStringLiteral("the built-in SQL language service is available"));
    languageService->ensureDocumentOpen(queryPath, QString::fromUtf8(queryContent), 1);

    // --- document symbols (the Outline source) ---------------------------------------------
    QList<SuDocumentSymbol> symbols;
    bool symbolsReady = false;
    quint64 symbolsToken = 0;
    QObject::connect(languageService, &SuLanguageService::documentSymbolsReady, &app,
                     [&](quint64 token, const QList<SuDocumentSymbol>& answer)
    {
        if (token == symbolsToken)
        {
            symbols = answer;
            symbolsReady = true;
        }
    });
    symbolsToken = languageService->requestDocumentSymbols(schemaPath);
    check(symbolsToken != 0 && waitFor(
                                   [&]()
    {
        return symbolsReady;
    }),
          QStringLiteral("documentSymbols answers for a SQL file"));
    bool hasUsers = false;
    bool hasColumns = false;
    bool hasView = false;
    for (const SuDocumentSymbol& symbol : symbols)
    {
        if (symbol.name == QStringLiteral("users"))
        {
            hasUsers = true;
            hasColumns = symbol.children.size() == 3 && symbol.children.at(0).name == QStringLiteral("id") &&
                         symbol.children.at(1).name == QStringLiteral("name") &&
                         symbol.children.at(2).name == QStringLiteral("role");
        }
        hasView = hasView || symbol.name == QStringLiteral("active_users");
    }
    check(hasUsers && hasColumns, QStringLiteral("CREATE TABLE appears with its columns as child symbols"));
    check(hasView, QStringLiteral("CREATE VIEW appears in documentSymbols"));

    // --- hover -----------------------------------------------------------------------------
    SuHover hover;
    bool hoverReady = false;
    quint64 hoverToken = 0;
    QObject::connect(languageService, &SuLanguageService::hoverReady, &app, [&](quint64 token, const SuHover& answer)
    {
        if (token == hoverToken)
        {
            hover = answer;
            hoverReady = true;
        }
    });
    hoverToken =
        languageService->requestHover(queryPath, positionOf(QString::fromUtf8(queryContent), QStringLiteral("name")));
    check(hoverToken != 0 && waitFor(
                                 [&]()
    {
        return hoverReady;
    }),
          QStringLiteral("hover answers for a SQL column reference"));
    check(hover.markdown && hover.text.contains(QStringLiteral("COLUMN")) &&
              hover.text.contains(QStringLiteral("TEXT")) && hover.text.contains(QStringLiteral("users")),
          QStringLiteral("column hover shows the table, column type and declaration file"));

    hoverReady = false;
    hoverToken = 0;
    hover = {};
    hoverToken =
        languageService->requestHover(aliasPath, positionOf(QString::fromUtf8(aliasContent), QStringLiteral("name")));
    check(hoverToken != 0 && waitFor(
                                 [&]()
    {
        return hoverReady;
    }),
          QStringLiteral("hover answers through a table alias"));
    check(hover.markdown && hover.text.contains(QStringLiteral("COLUMN")) &&
              hover.text.contains(QStringLiteral("users.name")),
          QStringLiteral("a qualified alias column resolves to its table column"));

    // --- definition ------------------------------------------------------------------------
    QList<SuLocation> locations;
    bool definitionReady = false;
    quint64 definitionToken = 0;
    QObject::connect(languageService, &SuLanguageService::definitionReady, &app,
                     [&](quint64 token, const QList<SuLocation>& answer)
    {
        if (token == definitionToken)
        {
            locations = answer;
            definitionReady = true;
        }
    });
    definitionToken = languageService->requestDefinition(
        queryPath, positionOf(QString::fromUtf8(queryContent), QStringLiteral("users")));
    check(definitionToken != 0 && waitFor(
                                      [&]()
    {
        return definitionReady;
    }),
          QStringLiteral("definition answers for a SQL table reference"));
    check(!locations.isEmpty() && locations.first().path == schemaPath && locations.first().range.start.line == 1,
          QStringLiteral("a table reference resolves to its CREATE TABLE in another .sql file"));

    // --- completion ------------------------------------------------------------------------
    QList<SuCompletionItem> completionItems;
    bool completionReady = false;
    quint64 completionToken = 0;
    QObject::connect(languageService, &SuLanguageService::completionReady, &app,
                     [&](quint64 token, const QList<SuCompletionItem>& items)
    {
        if (token == completionToken)
        {
            completionItems = items;
            completionReady = true;
        }
    });
    const QString queryText = QString::fromUtf8(queryContent);
    const SuTextPosition completionPosition { 1, 7 }; // after "SELECT " on the second line
    completionToken = languageService->requestCompletion(queryPath, completionPosition);
    check(completionToken != 0 && waitFor(
                                      [&]()
    {
        return completionReady;
    }),
          QStringLiteral("completion answers for a SQL SELECT"));
    bool hasKeyword = false;
    bool hasTable = false;
    bool hasColumn = false;
    for (const SuCompletionItem& item : completionItems)
    {
        hasKeyword = hasKeyword || item.label == QStringLiteral("SELECT");
        hasTable = hasTable || item.label == QStringLiteral("users");
        hasColumn = hasColumn || item.label == QStringLiteral("name");
    }
    check(hasKeyword && hasTable && hasColumn,
          QStringLiteral("completion offers SQL keywords, project tables and their columns"));
    Q_UNUSED(queryText)

    completionReady = false;
    completionToken = 0;
    completionItems.clear();
    completionToken = languageService->requestCompletion(aliasPath, { 0, 9 });
    check(completionToken != 0 && waitFor(
                                      [&]()
    {
        return completionReady;
    }),
          QStringLiteral("completion answers after an alias dot"));
    bool aliasHasName = false;
    for (const SuCompletionItem& item : completionItems)
    {
        aliasHasName = aliasHasName || item.label == QStringLiteral("name");
    }
    check(aliasHasName, QStringLiteral("an alias-qualified completion offers that table's columns"));

    // --- editor view, syntax and folding ---------------------------------------------------
    TestWindow window;
    window.setId(QStringLiteral("sql-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, schemaPath);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .sql file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuSqlEditor"),
          QStringLiteral("the SQL plugin produced SuSqlEditor"));
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the SQL editor owns a syntax session"));

    auto* folding = textEditor->foldingController();
    check(folding != nullptr && folding->ranges().size() >= 2,
          QStringLiteral("CREATE TABLE and its column list produce fold ranges"));

    textEditor->document()->adjustSize();
    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    check(colorAtText(textEditor->document(), QStringLiteral("CREATE")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("SQL keywords are colored as keywords"));
    check(colorAtText(textEditor->document(), QStringLiteral("BIGINT")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("SQL types are colored as types"));
    check(colorAtText(textEditor->document(), QStringLiteral("'member'")) == theme.color(SuHighlightRole::String),
          QStringLiteral("SQL string literals are colored as strings"));
    check(colorAtText(textEditor->document(), QStringLiteral("-- schema comment")) ==
              theme.color(SuHighlightRole::Comment),
          QStringLiteral("SQL line comments are colored as comments"));

    const auto handler = textEditor->commandHandlers();
    check(handler.contains(QString(SuEditorActionIds::GoToDefinition)) &&
              handler.contains(QString(SuEditorActionIds::Completion)),
          QStringLiteral("the SQL editor exposes Go to Definition and Complete Symbol"));

    // --- SQL comment toggle ----------------------------------------------------------------
    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the SQL editor has a text viewer"));
    if (viewer)
    {
        QTextCursor cursor { textEditor->document()->findBlockByNumber(1) };
        viewer->setTextCursor(cursor);
        const QString original = textEditor->document()->findBlockByNumber(1).text();
        const auto toggleComment = [viewer]()
        {
            QKeyEvent event { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/") };
            QApplication::sendEvent(viewer->inputWidget(), &event);
        };
        toggleComment();
        check(textEditor->document()->findBlockByNumber(1).text() == QStringLiteral("-- ") + original,
              QStringLiteral("Ctrl+/ comments a SQL line with --"));
        toggleComment();
        check(textEditor->document()->findBlockByNumber(1).text() == original,
              QStringLiteral("Ctrl+/ toggles the SQL comment back"));
    }

    // --- Outline ---------------------------------------------------------------------------
    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the SQL editor provides an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        outline->refresh();
        QAbstractItemModel* source = outline->sourceModel();
        check(source != nullptr, QStringLiteral("the SQL Outline proxy has a documentSymbol source model"));
        if (source)
        {
            check(waitFor(
                      [source]()
            {
                return source->rowCount() > 0;
            }),
                  QStringLiteral("the SQL Outline populates from the language service"));
            bool outlineHasUsers = false;
            bool outlineHasColumns = false;
            for (int row = 0; row < source->rowCount(); ++row)
            {
                const QModelIndex index = source->index(row, 0);
                if (source->data(index).toString() == QStringLiteral("users"))
                {
                    outlineHasUsers = true;
                    outlineHasColumns = source->rowCount(index) == 3 &&
                                        source->data(source->index(0, 0, index)).toString() == QStringLiteral("id");
                }
            }
            check(outlineHasUsers && outlineHasColumns,
                  QStringLiteral("the SQL Outline nests table columns under the table"));
        }
    }

    // --- snapshot provider -----------------------------------------------------------------
    auto* provider = syntaxHighlightProviderForPath(schemaPath);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for SQL"));
    if (provider)
    {
        const SuTextHighlightSpans spans = provider->highlight(schemaPath, QString::fromUtf8(schemaContent));
        bool hasKeyword = false;
        bool hasType = false;
        bool hasString = false;
        bool hasComment = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasKeyword = hasKeyword || span.role == SuHighlightRole::Keyword;
            hasType = hasType || span.role == SuHighlightRole::Type;
            hasString = hasString || span.role == SuHighlightRole::String;
            hasComment = hasComment || span.role == SuHighlightRole::Comment;
        }
        check(hasKeyword && hasType && hasString && hasComment,
              QStringLiteral("SQL snapshot highlighting returns keyword, type, string and comment roles"));
    }

    return failures == 0 ? 0 : 1;
}
