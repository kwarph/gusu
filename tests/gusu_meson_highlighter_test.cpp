// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Meson tree-sitter highlighting: the vendored grammar parses a meson.build and the upstream
// query roles map onto the editor vocabulary (including the conditional/repeat/boolean
// captures the generic vocabulary does not name).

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

extern "C" const TSLanguage* tree_sitter_meson(void);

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

QColor colorAt(const QTextBlock& block, int position)
{
    if (!block.isValid() || !block.layout() || position < 0)
    {
        return {};
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (position >= range.start && position < range.start + range.length)
        {
            return range.format.foreground().color();
        }
    }
    return {};
}

QTextBlock blockContaining(const QTextDocument& document, const QString& needle)
{
    for (QTextBlock block = document.firstBlock(); block.isValid(); block = block.next())
    {
        if (block.text().contains(needle))
        {
            return block;
        }
    }
    return {};
}

void checkRole(const QTextDocument& document,
               const SuEditorTheme& theme,
               const QString& needle,
               const QString& token,
               SuHighlightRole role,
               const QString& message)
{
    const QTextBlock block = blockContaining(document, needle);
    const int position = block.isValid() ? block.text().indexOf(token) : -1;
    check(block.isValid() && position >= 0 && colorAt(block, position) == theme.color(role), message);
}

QByteArray readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return file.readAll();
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-meson-highlighter-test"));

    const QByteArray highlights = readFile(QStringLiteral(GUSU_MESON_HIGHLIGHTS));
    const QByteArray folds = readFile(QStringLiteral(GUSU_MESON_FOLDS));
    check(!highlights.isEmpty() && !folds.isEmpty(), QStringLiteral("the Meson queries are readable"));

    SuTreeSitterLanguage language;
    language.id = QStringLiteral("meson");
    language.grammarFn = &tree_sitter_meson;
    language.queries.insert(QStringLiteral("highlights"), highlights);
    language.queries.insert(QStringLiteral("folds"), folds);
    language.captureRoles.insert(QStringLiteral("conditional"), SuHighlightRole::Keyword);
    language.captureRoles.insert(QStringLiteral("repeat"), SuHighlightRole::Keyword);
    language.captureRoles.insert(QStringLiteral("boolean"), SuHighlightRole::Builtin);

    const QString source = QStringLiteral(
        "# a comment\n"
        "project('demo', 'cpp', default_options: ['warning_level=2'])\n"
        "sources = files('main.cpp', 'util.cpp')\n"
        "executable('demo', sources, install: true)\n"
        "if get_option('tests')\n"
        "  test('unit', executable('unit', 'test.cpp'))\n"
        "endif\n"
        "foreach item : ['a', 'b']\n"
        "  message(item)\n"
        "endforeach\n");
    QTextDocument document;
    document.setPlainText(source);

    SuDocumentSyntax syntax { &document, language };
    check(syntax.isAvailable(), QStringLiteral("the Meson syntax session is available"));
    check(syntax.query(QStringLiteral("highlights")) != nullptr, QStringLiteral("the Meson highlights query compiles"));
    check(syntax.query(QStringLiteral("folds")) != nullptr, QStringLiteral("the Meson folds query compiles"));

    SuTreeSitterHighlighter highlighter { &document, &syntax };
    check(highlighter.isAvailable(), QStringLiteral("the Meson highlighter is available"));
    const SuEditorTheme theme = SuEditorTheme::light();
    highlighter.setTheme(theme);
    highlighter.rehighlight();
    document.adjustSize();

    checkRole(document, theme, QStringLiteral("# a comment"), QStringLiteral("a comment"), SuHighlightRole::Comment,
              QStringLiteral("comments use the Comment role"));
    checkRole(document, theme, QStringLiteral("project("), QStringLiteral("project"), SuHighlightRole::Function,
              QStringLiteral("command names use the Function role"));
    checkRole(document, theme, QStringLiteral("'demo'"), QStringLiteral("'demo'"), SuHighlightRole::String,
              QStringLiteral("quoted arguments use the String role"));
    checkRole(document, theme, QStringLiteral("executable("), QStringLiteral("executable"), SuHighlightRole::Function,
              QStringLiteral("target functions use the Function role"));
    checkRole(document, theme, QStringLiteral("if get_option"), QStringLiteral("if"), SuHighlightRole::Keyword,
              QStringLiteral("if uses the Keyword role"));
    checkRole(document, theme, QStringLiteral("foreach item"), QStringLiteral("foreach"), SuHighlightRole::Keyword,
              QStringLiteral("foreach uses the Keyword role"));
    checkRole(document, theme, QStringLiteral("install: true"), QStringLiteral("install"), SuHighlightRole::Field,
              QStringLiteral("keyword arguments use the Field role"));
    checkRole(document, theme, QStringLiteral("install: true"), QStringLiteral("true"), SuHighlightRole::Builtin,
              QStringLiteral("booleans use the Builtin role"));

    return failures == 0 ? 0 : 1;
}
