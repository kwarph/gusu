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

extern "C" const TSLanguage* tree_sitter_toml(void);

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
QColor colorAt(const QTextDocument& document, const QString& line, const QString& token)
{
    for (QTextBlock block = document.firstBlock(); block.isValid(); block = block.next())
    {
        int index = block.text().indexOf(line);
        if (index < 0 || !block.layout())
        {
            continue;
        }
        index = block.text().indexOf(token, index);
        if (index < 0)
        {
            continue;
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("toml");
    language.grammarFn = &tree_sitter_toml;
    language.queries.insert(QStringLiteral("highlights"), readFile(QStringLiteral(GUSU_TOML_HIGHLIGHTS)));
    language.queries.insert(QStringLiteral("folds"), readFile(QStringLiteral(GUSU_TOML_FOLDS)));
    language.captureRoles.insert(QStringLiteral("constant"), SuHighlightRole::Builtin);

    const QString source = QStringLiteral(
        "# manifest\n"
        "[package]\n"
        "name = \"demo\"\n"
        "edition = \"2021\"\n"
        "publish = false\n"
        "\n"
        "[dependencies]\n"
        "local = { path = \"../local\", features = [\"x\"] }\n");
    QTextDocument document;
    document.setPlainText(source);
    SuDocumentSyntax syntax { &document, language };
    check(syntax.isAvailable(), QStringLiteral("the TOML syntax session is available"));
    check(syntax.query(QStringLiteral("highlights")) != nullptr, QStringLiteral("the TOML highlights query compiles"));
    check(syntax.query(QStringLiteral("folds")) != nullptr, QStringLiteral("the TOML folds query compiles"));
    SuTreeSitterHighlighter highlighter { &document, &syntax };
    const SuEditorTheme theme = SuEditorTheme::light();
    highlighter.setTheme(theme);
    highlighter.rehighlight();
    document.adjustSize();

    check(colorAt(document, QStringLiteral("# manifest"), QStringLiteral("manifest")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("comments use the Comment role"));
    check(colorAt(document, QStringLiteral("name ="), QStringLiteral("name")) == theme.color(SuHighlightRole::Field),
          QStringLiteral("keys use the Field role"));
    check(colorAt(document, QStringLiteral("name ="), QStringLiteral("demo")) == theme.color(SuHighlightRole::String),
          QStringLiteral("strings use the String role"));
    check(colorAt(document, QStringLiteral("publish = false"), QStringLiteral("false")) ==
              theme.color(SuHighlightRole::Builtin),
          QStringLiteral("booleans use the Builtin role"));
    return failures == 0 ? 0 : 1;
}
