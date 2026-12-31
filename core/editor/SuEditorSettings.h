// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QFont>
#include <QLatin1String>
#include <QString>

QT_BEGIN_NAMESPACE

class QAction;
class QObject;
class SuTextViewer;

/**
 * @struct SuEditorSettings
 * @brief The workspace-level editor presentation/input settings.
 *
 * @details The values live under `gusu/editor/*` in QcwSettings. The C/C++ preferences page
 * edits them; every SuTextEditor applies them and subscribes to the change topic, so a change
 * reaches open editors immediately. Formatting style is deliberately not here: clang-format's
 * project `.clang-format` remains authoritative.
 */
struct GUSU_EXPORT SuEditorSettings
{
    /// Serialized QFont (QFont::toString()); empty means the system fixed font.
    static constexpr QLatin1String FontKey { "gusu/editor/font" };
    /// The Select Font dialog lists fixed-pitch families only.
    static constexpr QLatin1String OnlyMonospacedFontsKey { "gusu/editor/onlyMonospacedFonts" };
    static constexpr QLatin1String TabWidthKey { "gusu/editor/tabWidth" };
    static constexpr QLatin1String InsertSpacesKey { "gusu/editor/insertSpaces" };
    /// Modal Vim editing; off by default (see docs/vim-mode-design.md).
    static constexpr QLatin1String VimKey { "gusu/editor/vim" };
    static constexpr QLatin1String WordWrapKey { "gusu/editor/wordWrap" };
    static constexpr QLatin1String ShowWhitespaceKey { "gusu/editor/showWhitespace" };
    static constexpr QLatin1String LineNumbersKey { "gusu/editor/lineNumbers" };
    /// The right-side overview ruler that maps problems, search hits and occurrences.
    static constexpr QLatin1String OverviewRulerKey { "gusu/editor/overviewRuler" };
    static constexpr QLatin1String AutoCompletionKey { "gusu/editor/completion/auto" };
    static constexpr QLatin1String CompletionMinCharsKey { "gusu/editor/completion/minChars" };
    static constexpr QLatin1String ProblemsInlineKey { "gusu/editor/problems/inline" };
    static constexpr QLatin1String ProblemsGutterKey { "gusu/editor/problems/gutter" };
    static constexpr QLatin1String ProblemLinesKey { "gusu/editor/problems/errorLine" };
    static constexpr QLatin1String InformationProblemsKey { "gusu/editor/problems/information" };
    /// Workspace default text encoding for files without a project override.
    static constexpr QLatin1String DefaultEncodingKey { "gusu/editor/encoding/default" };
    /// Project override stored in the project INI; an empty value inherits the workspace default.
    static constexpr QLatin1String ProjectEncodingKey { "gusu/editor/encoding/project" };
    /// Project-level path encoding rules as a JSON array under the same key in the project INI.
    static constexpr QLatin1String EncodingRulesKey { "gusu/editor/encoding/rules" };
    /// Whether a new UTF-8 file is created with a BOM.
    static constexpr QLatin1String NewFileBomKey { "gusu/editor/encoding/newFileBom" };
    /// The newline convention for new files: "LF" or "CRLF".
    static constexpr QLatin1String NewFileLineEndingKey { "gusu/editor/encoding/newFileLineEnding" };

    /// The application topic published after a page changes the values.
    static constexpr QLatin1String ChangedTopic { "app/gusu/editor/settingsChanged" };

    /// Per-editor zoom range and step (percent of the configured editor font).
    static constexpr int MinZoomPercent = 50;
    static constexpr int MaxZoomPercent = 300;
    static constexpr int ZoomStepPercent = 10;

    /// The serialized font chosen on the Editor page; empty keeps the system fixed font.
    QString font;
    /// The Select Font dialog shows only monospaced families while this is set.
    bool onlyMonospacedFonts { true };
    int tabWidth { 4 };
    bool insertSpaces { true };
    /// Starts the editor in Vim's Normal mode and routes keys through the modal layer.
    bool vim { false };
    bool wordWrap { false };
    /// Paint spaces and tabs as visible glyphs in the editor viewer.
    bool showWhitespace { false };
    bool lineNumbers { true };
    /// The right-side overview ruler (problems, search hits, occurrences).
    bool overviewRuler { true };
    /// Show the completion popup without an explicit completion command (Ctrl+Shift+Space).
    bool autoCompletion { true };
    /// Identifier characters typed before a word completion request is sent.
    int completionMinChars { 3 };
    /// Inline diagnostic squiggles and line tints.
    bool problemsInline { true };
    /// The severity column and its marks in the gutter.
    bool problemGutter { true };
    /// A full-line background on every error line, even when the range is precise.
    bool problemLines { false };
    /// Single underlines for information/note diagnostics (they are gutter/tooltip-only by default).
    bool informationProblems { false };
    /// The text encoding used when a file needs a fallback (no BOM and not strict UTF-8).
    QString defaultEncoding { QStringLiteral("UTF-8") };
    /// Write a BOM when creating a new UTF-8 file.
    bool newFileBom { false };
    /// "LF" or "CRLF" for newly created files.
    QString newFileLineEnding { QStringLiteral("LF") };

    static SuEditorSettings defaults();
    static SuEditorSettings load();
    static void save(const SuEditorSettings& settings);

    /// The configured font, or the system fixed font when the Editor page chose none.
    QFont resolvedFont() const;

    /// The platform's fixed-pitch font: the "System Default" fallback.
    static QFont systemFont();

    /**
     * @brief Applies the font, tab width and editor zoom to @p viewer.
     * @details Editors, consoles and diff panes all present code in a SuTextViewer but only the
     * editor owns the settings page; this is the one place that turns the values into a viewer
     * font plus tab stop so every such surface stays in step. @p zoomPercent scales the
     * configured font only; callers without zoom pass 100.
     */
    void applyTo(SuTextViewer* viewer, int zoomPercent = 100) const;

    /**
     * @brief Creates a checkable action that mirrors and writes the workspace word-wrap setting.
     * @details The caller sets the action text, object name and tooltip in its own translation
     * context. The action stays in sync with changes made from another view or the main tool bar.
     */
    static QAction* createWordWrapAction(QObject* parent);

    /// Publishes ChangedTopic so every open editor reloads the values.
    static void publishChanged();
};

QT_END_NAMESPACE
