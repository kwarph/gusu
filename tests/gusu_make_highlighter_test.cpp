// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDocumentSyntax.h"
#include "SuEditorTheme.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"

#include <QApplication>
#include <QFile>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

extern "C" const TSLanguage* tree_sitter_make(void);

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

QByteArray readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
}

QColor colorAt(const QTextDocument& document, const QString& needle, const QString& token = {})
{
    for (QTextBlock block = document.firstBlock(); block.isValid(); block = block.next())
    {
        int index = block.text().indexOf(needle);
        if (index < 0 || !block.layout())
        {
            continue;
        }
        if (!token.isEmpty())
        {
            const int offset = block.text().indexOf(token, index);
            if (offset < 0 || offset >= index + needle.size())
            {
                continue;
            }
            index = offset;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.foreground().color();
            }
        }
    }
    return {};
}

void checkRole(const QTextDocument& document,
               const SuEditorTheme& theme,
               const QString& line,
               const QString& token,
               SuHighlightRole role,
               const QString& message)
{
    check(colorAt(document, line, token) == theme.color(role), message);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("make");
    language.grammarFn = &tree_sitter_make;
    language.queries.insert(QStringLiteral("highlights"), readFile(QStringLiteral(GUSU_MAKE_HIGHLIGHTS)));
    language.queries.insert(QStringLiteral("folds"), readFile(QStringLiteral(GUSU_MAKE_FOLDS)));
    language.captureRoles.insert(QStringLiteral("conditional"), SuHighlightRole::Keyword);

    const QString source = QStringLiteral(
        "# a comment\n"
        "CC := gcc\n"
        "SOURCES = main.c util.c\n"
        "all: app\n"
        "app: $(SOURCES)\n"
        "\t$(CC) -o app $(SOURCES)\n"
        "include config.mk\n"
        "ifeq ($(DEBUG),1)\n"
        "CFLAGS += -g\n"
        "endif\n");
    QTextDocument document;
    document.setPlainText(source);
    SuDocumentSyntax syntax { &document, language };
    check(syntax.isAvailable(), QStringLiteral("the Make syntax session is available"));
    check(syntax.query(QStringLiteral("highlights")) != nullptr, QStringLiteral("the Make highlights query compiles"));
    check(syntax.query(QStringLiteral("folds")) != nullptr, QStringLiteral("the Make folds query compiles"));

    SuTreeSitterHighlighter highlighter { &document, &syntax };
    const SuEditorTheme theme = SuEditorTheme::light();
    highlighter.setTheme(theme);
    highlighter.rehighlight();
    document.adjustSize();

    checkRole(document, theme, QStringLiteral("# a comment"), QStringLiteral("a comment"), SuHighlightRole::Comment,
              QStringLiteral("comments use the Comment role"));
    checkRole(document, theme, QStringLiteral("CC := gcc"), QStringLiteral("CC"), SuHighlightRole::Variable,
              QStringLiteral("assignment names use the Variable role"));
    checkRole(document, theme, QStringLiteral("all: app"), QStringLiteral("all"), SuHighlightRole::Function,
              QStringLiteral("targets use the Function role"));
    checkRole(document, theme, QStringLiteral("app: $(SOURCES)"), QStringLiteral("SOURCES"), SuHighlightRole::Variable,
              QStringLiteral("variable references use the Variable role"));
    checkRole(document, theme, QStringLiteral("include config.mk"), QStringLiteral("config.mk"), SuHighlightRole::String,
              QStringLiteral("include paths use the String role"));
    checkRole(document, theme, QStringLiteral("ifeq"), QStringLiteral("ifeq"), SuHighlightRole::Keyword,
              QStringLiteral("conditionals use the Keyword role"));
    return failures == 0 ? 0 : 1;
}
