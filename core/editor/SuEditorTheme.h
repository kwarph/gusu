// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProblems.h"

#include <QColor>
#include <QPalette>
#include <QTextCharFormat>

#include <array>

QT_BEGIN_NAMESPACE

/**
 * @enum SuHighlightRole
 * @brief The syntax roles an editor highlighter can color.
 *
 * @details The roles are deliberately language-neutral; a language backend maps its captures or
 * lexer states onto them. Field is a class data member, distinct from a local variable or a
 * function; Normal is the document's ordinary text and is used for a fallback color, not for a
 * span that should stand out.
 */
enum class SuHighlightRole
{
    Normal,
    Keyword,
    Type,
    Builtin,
    Number,
    String,
    Comment,
    Preprocessor,
    Function,
    Field,
    Variable,
    Namespace,
    Macro,
    Operator,
    Count
};

inline constexpr int SuHighlightRoleCount = static_cast<int>(SuHighlightRole::Count);

/// Optional font style carried by a syntax role (the editor font family/size stay in settings).
struct SuEditorThemeStyle
{
    bool bold { false };
    bool italic { false };
    bool underline { false };
    bool strikeThrough { false };
};

/**
 * @class SuEditorTheme
 * @brief The color set used by SuHighlighter.
 *
 * @details The default tables are derived from the widget palette (light and dark).
 * `SuCppEditor` replaces the theme when the palette changes. An explicit theme or settings
 * source can set individual colors without changing the highlighter or the document.
 */
class GUSU_EXPORT SuEditorTheme
{
public:
    SuEditorTheme();

    /// The light default table, with normal text set to black.
    static SuEditorTheme light();

    /// The dark default table, with normal text set to near-white.
    static SuEditorTheme dark();

    /// Chooses light/dark from QPalette::Base and takes normal text from QPalette::Text.
    static SuEditorTheme fromPalette(const QPalette& palette);

    QColor color(SuHighlightRole role) const;
    void setColor(SuHighlightRole role, const QColor& color);
    SuEditorThemeStyle style(SuHighlightRole role) const;
    void setStyle(SuHighlightRole role, const SuEditorThemeStyle& style);

    QColor background() const;
    QColor foreground() const;
    QColor selectionBackground() const;
    QColor selectionForeground() const;
    QColor currentLine() const;
    QColor lineNumber() const;
    QColor gutterBackground() const;
    QColor rulerBackground() const;
    void setBackground(const QColor& color);
    void setForeground(const QColor& color);
    void setSelectionBackground(const QColor& color);
    void setSelectionForeground(const QColor& color);
    void setCurrentLine(const QColor& color);
    void setLineNumber(const QColor& color);
    void setGutterBackground(const QColor& color);
    void setRulerBackground(const QColor& color);
    void setIsDark(bool dark);

    QTextCharFormat format(SuHighlightRole role) const;

    /**
     * @brief The squiggle/gutter color for a diagnostic severity.
     * @details Diagnostic colors are intentionally independent of the light/dark syntax table:
     * error stays red, warning stays golden amber, info stays blue and note stays gray in both
     * themes. The editor never overrides the text foreground with it, only the underline and
     * the gutter token.
     */
    QColor diagnosticColor(SuProblemSeverity severity) const;

    /// The same color with a low alpha, for the full-line fallback and an optional line tint.
    QColor diagnosticBackground(SuProblemSeverity severity) const;

    bool isDark() const;

private:
    std::array<QColor, SuHighlightRoleCount> mColors;
    std::array<SuEditorThemeStyle, SuHighlightRoleCount> mStyles;
    QColor mBackground;
    QColor mForeground;
    QColor mSelectionBackground;
    QColor mSelectionForeground;
    QColor mCurrentLine;
    QColor mLineNumber;
    QColor mGutterBackground;
    QColor mRulerBackground;
    bool mIsDark { false };
};

QT_END_NAMESPACE
