// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownPreviewStyle.h"

#include <QColor>
#include <QPalette>

QT_BEGIN_NAMESPACE

namespace
{
QColor previewTextColor(const QPalette& palette)
{
    return palette.color(QPalette::Base).lightness() < 128 ? QColor { 0xc9, 0xd1, 0xd9 } : QColor { 0x24, 0x29, 0x2f };
}

QColor previewMutedTextColor(const QPalette& palette)
{
    return palette.color(QPalette::Base).lightness() < 128 ? QColor { 0x8b, 0x94, 0x9e } : QColor { 0x57, 0x60, 0x6a };
}

QColor previewBorderColor(const QPalette& palette)
{
    return palette.color(QPalette::Base).lightness() < 128 ? QColor { 0x30, 0x36, 0x3d } : QColor { 0xd0, 0xd7, 0xde };
}

QColor previewLinkColor(const QPalette& palette)
{
    return palette.color(QPalette::Base).lightness() < 128 ? QColor { 0x58, 0xa6, 0xff } : QColor { 0x09, 0x69, 0xda };
}

QColor previewCodeBackgroundColor(const QPalette& palette)
{
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    constexpr qreal tint = 0.08;
    return QColor::fromRgbF(base.redF() * (1.0 - tint) + text.redF() * tint,
                            base.greenF() * (1.0 - tint) + text.greenF() * tint,
                            base.blueF() * (1.0 - tint) + text.blueF() * tint, base.alphaF());
}

QString cssColor(const QColor& color)
{
    QColor opaque = color;
    opaque.setAlpha(255);
    return opaque.name(QColor::HexRgb);
}
} // namespace

QString SuMarkdownPreviewStyle::styleSheet(const QPalette& palette)
{
    const QString base = cssColor(palette.color(QPalette::Base));
    const QString text = cssColor(previewTextColor(palette));
    const QString muted = cssColor(previewMutedTextColor(palette));
    const QString border = cssColor(previewBorderColor(palette));
    const QString link = cssColor(previewLinkColor(palette));
    const QString codeBackground = cssColor(previewCodeBackgroundColor(palette));
    const QString selectionBackground = cssColor(palette.color(QPalette::Highlight));
    const QString selectionText = cssColor(palette.color(QPalette::HighlightedText));

    QString css = QStringLiteral(R"CSS(
html {
    background-color: @BASE@;
}
body {
    margin: 0;
    padding: 32px;
    background-color: @BASE@;
    color: @TEXT@;
    font-family: sans-serif;
    font-size: 16px;
    line-height: 1.6;
    overflow-wrap: break-word;
}
::selection {
    background-color: @SELECTIONBG@;
    color: @SELECTIONTEXT@;
}
h1, h2, h3, h4, h5, h6 {
    margin-top: 24px;
    margin-bottom: 16px;
    font-weight: 700;
    line-height: 1.25;
}
h1 {
    margin-top: 0;
    padding-bottom: 0.3em;
    border-bottom: 1px solid @BORDER@;
    font-size: 2em;
}
h2 {
    padding-bottom: 0.3em;
    border-bottom: 1px solid @BORDER@;
    font-size: 1.5em;
}
h3 { font-size: 1.25em; }
h4 { font-size: 1em; }
h5 { font-size: 0.875em; }
h6 { color: @MUTED@; font-size: 0.85em; }
p {
    margin-top: 0;
    margin-bottom: 16px;
}
a {
    color: @LINK@;
    text-decoration: none;
    overflow-wrap: anywhere;
}
a:hover {
    text-decoration: underline;
}
strong { font-weight: 700; }
del { text-decoration: line-through; }
ul, ol {
    margin-top: 0;
    margin-bottom: 16px;
    padding-left: 32px;
}
li { margin-top: 4px; margin-bottom: 4px; }
li.task-list-item { list-style-type: none; }
li.task-list-item input { margin-right: 4px; }
blockquote {
    margin-top: 0;
    margin-bottom: 16px;
    padding-left: 16px;
    padding-right: 16px;
    color: @MUTED@;
    border-left: 4px solid @BORDER@;
}
hr {
    margin-top: 24px;
    margin-bottom: 24px;
    border: 0;
    border-top: 1px solid @BORDER@;
}
.gusu-table-wrap {
    max-width: 100%;
    margin-top: 0;
    margin-bottom: 16px;
    overflow-x: auto;
    overflow-y: hidden;
    scrollbar-color: @MUTED@ @BASE@;
}
table {
    width: auto;
    max-width: 100%;
    margin: 0;
    border-collapse: collapse;
    border-spacing: 0;
}
th, td {
    padding: 6px 13px;
    border: 1px solid @BORDER@;
    overflow-wrap: break-word;
}
th {
    background-color: @CODEBG@;
    font-weight: 700;
}
img {
    max-width: 100%;
    max-height: 100vh;
    height: auto;
}
code {
    padding: 2px 4px;
    border-radius: 4px;
    background-color: @CODEBG@;
    font-family: monospace;
    font-size: 87.5%;
    color: @TEXT@;
}
pre {
    margin-top: 0;
    margin-bottom: 16px;
    padding: 16px;
    border-radius: 6px;
    background-color: @CODEBG@;
    line-height: 1.45;
    white-space: pre;
    max-height: 60vh;
    overflow-x: auto;
    overflow-y: auto;
    scrollbar-color: @MUTED@ @BASE@;
}
pre code {
    padding: 0;
    border-radius: 0;
    background-color: transparent;
    font-size: 87.5%;
    white-space: pre;
}
.gusu-code-block {
    position: relative;
    margin-top: 0;
    margin-bottom: 16px;
}
.gusu-code-block > pre {
    margin-bottom: 0;
}
.gusu-copy-code {
    position: absolute;
    top: 8px;
    right: 8px;
    padding: 2px 8px;
    border: 1px solid @BORDER@;
    border-radius: 6px;
    background-color: @BASE@;
    color: @MUTED@;
    font-family: sans-serif;
    font-size: 12px;
    text-decoration: none;
}
)CSS");
    css.replace(QStringLiteral("@BASE@"), base);
    css.replace(QStringLiteral("@TEXT@"), text);
    css.replace(QStringLiteral("@MUTED@"), muted);
    css.replace(QStringLiteral("@BORDER@"), border);
    css.replace(QStringLiteral("@LINK@"), link);
    css.replace(QStringLiteral("@CODEBG@"), codeBackground);
    css.replace(QStringLiteral("@SELECTIONBG@"), selectionBackground);
    css.replace(QStringLiteral("@SELECTIONTEXT@"), selectionText);
    return css;
}

QT_END_NAMESPACE
