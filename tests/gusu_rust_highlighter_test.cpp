// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuRustTreeSitterHighlighter: the curated predicate-free Rust query plus the value refinements.

#include "SuDocumentSyntax.h"
#include "SuEditorTheme.h"
#include "SuRustTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"

#include <QApplication>
#include <QFile>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

extern "C" const TSLanguage* tree_sitter_rust(void);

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

QColor colorAt(const QTextDocument& document, int lineNumber, const QString& token)
{
    QTextBlock block = document.firstBlock();
    for (int line = 1; line < lineNumber && block.isValid(); ++line)
    {
        block = block.next();
    }
    if (!block.isValid() || !block.layout())
    {
        return {};
    }
    const int index = block.text().indexOf(token);
    if (index < 0)
    {
        return {};
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (index >= range.start && index < range.start + range.length)
        {
            return range.format.foreground().color();
        }
    }
    return {};
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    SuTreeSitterLanguage language;
    language.id = QStringLiteral("rust");
    language.grammarFn = &tree_sitter_rust;
    language.queries.insert(QStringLiteral("highlights"), readFile(QStringLiteral(GUSU_RUST_HIGHLIGHTS)));
    language.queries.insert(QStringLiteral("folds"), readFile(QStringLiteral(GUSU_RUST_FOLDS)));
    language.captureRoles.insert(QStringLiteral("type.builtin"), SuHighlightRole::Builtin);
    language.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
    language.captureRoles.insert(QStringLiteral("function.macro"), SuHighlightRole::Macro);
    language.captureRoles.insert(QStringLiteral("attribute"), SuHighlightRole::Preprocessor);
    language.captureRoles.insert(QStringLiteral("label"), SuHighlightRole::Type);
    language.refineCaptureRoles = true;

    const QString source = QStringLiteral(
        "//! Crate docs\n"
        "use std::collections::HashMap;\n"
        "\n"
        "#[derive(Debug)]\n"
        "pub struct Holder<'a, T: Clone> {\n"
        "    item: &'a T,\n"
        "    counts: HashMap<String, u32>,\n"
        "}\n"
        "\n"
        "impl<'a, T: Clone> Holder<'a, T> {\n"
        "    pub fn value(&self) -> &'a T {\n"
        "        println!(\"value: {}\", MAX_SIZE);\n"
        "        self.item\n"
        "    }\n"
        "}\n"
        "\n"
        "const MAX_SIZE: usize = 3;\n"
        "\n"
        "fn main() {\n"
        "    let mut h = Holder { item: &1, counts: HashMap::new() };\n"
        "    let x = Some(h.value());\n"
        "    let y = 42_u32;\n"
        "    let c = 'x';\n"
        "}\n"
        "\n"
        "fn bonus() {\n"
        "    let items = [1, 2];\n"
        "    assert_eq!(add_bonus(1, 2), 3);\n"
        "    assert_eq!(items[0], 1);\n"
        "}\n");

    QTextDocument document;
    document.setPlainText(source);
    const QString original = document.toPlainText();

    SuDocumentSyntax syntax { &document, language };
    check(syntax.isAvailable(), QStringLiteral("the Rust grammar accepts the sample"));
    check(syntax.query(QStringLiteral("folds")) != nullptr, QStringLiteral("the folds query compiles"));

    SuRustTreeSitterHighlighter highlighter { &document, &syntax };
    check(highlighter.isAvailable(), QStringLiteral("the Rust highlighter is available"));

    const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
    highlighter.setTheme(theme);
    check(colorAt(document, 1, QStringLiteral("//! Crate docs")) == theme.color(SuHighlightRole::Comment),
          QStringLiteral("line/doc comments use the Comment role"));
    check(colorAt(document, 10, QStringLiteral("impl")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("keywords use the Keyword role"));
    check(colorAt(document, 5, QStringLiteral("Holder")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("type names use the Type role"));
    check(colorAt(document, 7, QStringLiteral("u32")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("primitive types use the Builtin role"));
    check(colorAt(document, 12, QStringLiteral("println")) == theme.color(SuHighlightRole::Macro),
          QStringLiteral("macro invocations use the Macro role"));
    check(colorAt(document, 4, QStringLiteral("#[derive(Debug)]")) == theme.color(SuHighlightRole::Preprocessor),
          QStringLiteral("attributes use the Preprocessor role"));
    check(colorAt(document, 5, QStringLiteral("'a")) == theme.color(SuHighlightRole::Type),
          QStringLiteral("lifetimes use the Type role"));
    check(colorAt(document, 12, QStringLiteral("\"value: {}\"")) == theme.color(SuHighlightRole::String),
          QStringLiteral("string literals use the String role"));
    check(colorAt(document, 22, QStringLiteral("42_u32")) == theme.color(SuHighlightRole::Number),
          QStringLiteral("numeric literals use the Number role"));
    check(colorAt(document, 12, QStringLiteral("MAX_SIZE")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("SCREAMING_SNAKE constants are refined to Builtin"));
    check(colorAt(document, 21, QStringLiteral("Some")) == theme.color(SuHighlightRole::Builtin),
          QStringLiteral("CamelCase constructors are refined to Builtin"));
    check(colorAt(document, 28, QStringLiteral("add_bonus")) == theme.color(SuHighlightRole::Function),
          QStringLiteral("a call inside a macro token tree takes the Function role"));
    check(colorAt(document, 29, QStringLiteral("items")) == theme.color(SuHighlightRole::Variable),
          QStringLiteral("an indexed identifier inside a macro stays a Variable"));
    check(document.toPlainText() == original, QStringLiteral("highlighting does not change the document text"));

    return failures == 0 ? 0 : 1;
}
