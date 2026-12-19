// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorTheme.h"

#include "SuEditorThemeManager.h"
#include "SuProblemVisuals.h"

QT_BEGIN_NAMESPACE

namespace
{
void setLightColors(std::array<QColor, SuHighlightRoleCount>& colors)
{
    colors[static_cast<int>(SuHighlightRole::Normal)] = QColor { QStringLiteral("#1f1f1f") };
    colors[static_cast<int>(SuHighlightRole::Keyword)] = QColor { QStringLiteral("#0000c0") };
    colors[static_cast<int>(SuHighlightRole::Type)] = QColor { QStringLiteral("#267f99") };
    colors[static_cast<int>(SuHighlightRole::Builtin)] = QColor { QStringLiteral("#7a3e9d") };
    colors[static_cast<int>(SuHighlightRole::Number)] = QColor { QStringLiteral("#098658") };
    colors[static_cast<int>(SuHighlightRole::String)] = QColor { QStringLiteral("#a31515") };
    colors[static_cast<int>(SuHighlightRole::Comment)] = QColor { QStringLiteral("#6f6f6f") };
    colors[static_cast<int>(SuHighlightRole::Preprocessor)] = QColor { QStringLiteral("#808000") };
    colors[static_cast<int>(SuHighlightRole::Function)] = QColor { QStringLiteral("#795e26") };
    colors[static_cast<int>(SuHighlightRole::Field)] = QColor { QStringLiteral("#b45309") };
    colors[static_cast<int>(SuHighlightRole::Variable)] = QColor { QStringLiteral("#001080") };
    colors[static_cast<int>(SuHighlightRole::Namespace)] = QColor { QStringLiteral("#267f99") };
    colors[static_cast<int>(SuHighlightRole::Macro)] = QColor { QStringLiteral("#795e26") };
    colors[static_cast<int>(SuHighlightRole::Operator)] = QColor { QStringLiteral("#1f1f1f") };
}

void setDarkColors(std::array<QColor, SuHighlightRoleCount>& colors)
{
    colors[static_cast<int>(SuHighlightRole::Normal)] = QColor { QStringLiteral("#d4d4d4") };
    colors[static_cast<int>(SuHighlightRole::Keyword)] = QColor { QStringLiteral("#569cd6") };
    colors[static_cast<int>(SuHighlightRole::Type)] = QColor { QStringLiteral("#4ec9b0") };
    colors[static_cast<int>(SuHighlightRole::Builtin)] = QColor { QStringLiteral("#c586c0") };
    colors[static_cast<int>(SuHighlightRole::Number)] = QColor { QStringLiteral("#b5cea8") };
    colors[static_cast<int>(SuHighlightRole::String)] = QColor { QStringLiteral("#ce9178") };
    colors[static_cast<int>(SuHighlightRole::Comment)] = QColor { QStringLiteral("#9a9a9a") };
    colors[static_cast<int>(SuHighlightRole::Preprocessor)] = QColor { QStringLiteral("#d7ba7d") };
    colors[static_cast<int>(SuHighlightRole::Function)] = QColor { QStringLiteral("#dcdcaa") };
    colors[static_cast<int>(SuHighlightRole::Field)] = QColor { QStringLiteral("#e0a060") };
    colors[static_cast<int>(SuHighlightRole::Variable)] = QColor { QStringLiteral("#9cdcfe") };
    colors[static_cast<int>(SuHighlightRole::Namespace)] = QColor { QStringLiteral("#4ec9b0") };
    colors[static_cast<int>(SuHighlightRole::Macro)] = QColor { QStringLiteral("#d7ba7d") };
    colors[static_cast<int>(SuHighlightRole::Operator)] = QColor { QStringLiteral("#d4d4d4") };
}
} // namespace

SuEditorTheme::SuEditorTheme()
{
    setLightColors(mColors);
    mStyles[static_cast<int>(SuHighlightRole::Comment)].italic = true;
    mBackground = QColor { QStringLiteral("#ffffff") };
    mForeground = QColor { QStringLiteral("#1f1f1f") };
    mSelectionBackground = QColor { QStringLiteral("#add6ff") };
    mSelectionForeground = QColor { QStringLiteral("#1f1f1f") };
    mCurrentLine = QColor { QStringLiteral("#e4edf7") };
    mLineNumber = QColor { QStringLiteral("#6f6f6f") };
    mGutterBackground = QColor { QStringLiteral("#f5f5f5") };
    mRulerBackground = QColor { QStringLiteral("#f0f0f0") };
}

SuEditorTheme SuEditorTheme::light()
{
    return SuEditorTheme {};
}

SuEditorTheme SuEditorTheme::dark()
{
    SuEditorTheme theme;
    setDarkColors(theme.mColors);
    theme.mStyles[static_cast<int>(SuHighlightRole::Comment)].italic = true;
    theme.mBackground = QColor { QStringLiteral("#1e1e1e") };
    theme.mForeground = QColor { QStringLiteral("#d4d4d4") };
    theme.mSelectionBackground = QColor { QStringLiteral("#264f78") };
    theme.mSelectionForeground = QColor { QStringLiteral("#ffffff") };
    theme.mCurrentLine = QColor { QStringLiteral("#30383f") };
    theme.mLineNumber = QColor { QStringLiteral("#858585") };
    theme.mGutterBackground = QColor { QStringLiteral("#252526") };
    theme.mRulerBackground = QColor { QStringLiteral("#252526") };
    theme.mIsDark = true;
    return theme;
}

SuEditorTheme SuEditorTheme::fromPalette(const QPalette& palette)
{
    SuEditorTheme theme = SuEditorThemeManager::instance().current(palette);
    theme.setColor(SuHighlightRole::Normal,
                   theme.foreground().isValid() ? theme.foreground() : palette.color(QPalette::Text));
    return theme;
}

QColor SuEditorTheme::color(SuHighlightRole role) const
{
    const int index = static_cast<int>(role);
    if (index < 0 || index >= SuHighlightRoleCount)
    {
        return mColors[static_cast<int>(SuHighlightRole::Normal)];
    }
    return mColors[static_cast<std::size_t>(index)];
}

void SuEditorTheme::setColor(SuHighlightRole role, const QColor& color)
{
    if (role == SuHighlightRole::Count || !color.isValid())
    {
        return;
    }
    mColors[static_cast<std::size_t>(static_cast<int>(role))] = color;
}

SuEditorThemeStyle SuEditorTheme::style(SuHighlightRole role) const
{
    const int index = static_cast<int>(role);
    if (index < 0 || index >= SuHighlightRoleCount)
    {
        return {};
    }
    return mStyles[static_cast<std::size_t>(index)];
}

void SuEditorTheme::setStyle(SuHighlightRole role, const SuEditorThemeStyle& style)
{
    const int index = static_cast<int>(role);
    if (index < 0 || index >= SuHighlightRoleCount)
    {
        return;
    }
    mStyles[static_cast<std::size_t>(index)] = style;
}

QColor SuEditorTheme::background() const
{
    return mBackground;
}

QColor SuEditorTheme::foreground() const
{
    return mForeground;
}

QColor SuEditorTheme::selectionBackground() const
{
    return mSelectionBackground;
}

QColor SuEditorTheme::selectionForeground() const
{
    return mSelectionForeground;
}

QColor SuEditorTheme::currentLine() const
{
    return mCurrentLine;
}

QColor SuEditorTheme::lineNumber() const
{
    return mLineNumber;
}

QColor SuEditorTheme::gutterBackground() const
{
    return mGutterBackground;
}

QColor SuEditorTheme::rulerBackground() const
{
    return mRulerBackground;
}

void SuEditorTheme::setBackground(const QColor& color)
{
    if (color.isValid())
    {
        mBackground = color;
    }
}

void SuEditorTheme::setForeground(const QColor& color)
{
    if (color.isValid())
    {
        mForeground = color;
    }
}

void SuEditorTheme::setSelectionBackground(const QColor& color)
{
    if (color.isValid())
    {
        mSelectionBackground = color;
    }
}

void SuEditorTheme::setSelectionForeground(const QColor& color)
{
    if (color.isValid())
    {
        mSelectionForeground = color;
    }
}

void SuEditorTheme::setCurrentLine(const QColor& color)
{
    if (color.isValid())
    {
        mCurrentLine = color;
    }
}

void SuEditorTheme::setLineNumber(const QColor& color)
{
    if (color.isValid())
    {
        mLineNumber = color;
    }
}

void SuEditorTheme::setGutterBackground(const QColor& color)
{
    if (color.isValid())
    {
        mGutterBackground = color;
    }
}

void SuEditorTheme::setRulerBackground(const QColor& color)
{
    if (color.isValid())
    {
        mRulerBackground = color;
    }
}

void SuEditorTheme::setIsDark(bool dark)
{
    mIsDark = dark;
}

QTextCharFormat SuEditorTheme::format(SuHighlightRole role) const
{
    QTextCharFormat format;
    format.setForeground(color(role));
    const SuEditorThemeStyle roleStyle = style(role);
    format.setFontWeight(roleStyle.bold ? QFont::Bold : QFont::Normal);
    format.setFontItalic(roleStyle.italic);
    format.setFontUnderline(roleStyle.underline);
    format.setFontStrikeOut(roleStyle.strikeThrough);
    return format;
}

QColor SuEditorTheme::diagnosticColor(SuProblemSeverity severity) const
{
    // One fixed palette for light and dark; see SuProblemVisuals.
    return SuProblemVisuals::color(severity);
}

QColor SuEditorTheme::diagnosticBackground(SuProblemSeverity severity) const
{
    QColor color = diagnosticColor(severity);
    switch (severity)
    {
    case SuProblemSeverity::Error:
        color.setAlpha(26);
        break;
    case SuProblemSeverity::Warning:
        color.setAlpha(20);
        break;
    case SuProblemSeverity::Info:
    case SuProblemSeverity::Note:
        color.setAlpha(16);
        break;
    }
    return color;
}

bool SuEditorTheme::isDark() const
{
    return mIsDark;
}

QT_END_NAMESPACE
