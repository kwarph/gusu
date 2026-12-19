// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QChar>
#include <QString>

QT_BEGIN_NAMESPACE

class QKeyEvent;
class QTextDocument;
class SuVimHost;
class SuVimModePrivate;

/**
 * @class SuVimMode
 * @brief Per-editor Vim-like modal editing state machine.
 *
 * @details Enabled by `gusu/editor/vim` (false by default). One instance belongs to each
 * `SuTextEditor` while the setting is on. It consumes keys in Normal, Replace, Visual,
 * VisualLine, VisualBlock, OperatorPending and CommandLine modes. In Insert it only takes
 * Esc/Ctrl+[ so typing, completion, auto-pair and auto-indent keep the editor's normal
 * behavior; Replace consumes typed text and performs the overwrite itself. All edits go through
 * `QTextCursor`, and the editor supplies its own policies through `SuVimHost`.
 *
 * @par Modes
 * - Normal: cursor on a character; block cursor.
 * - Insert: `i I a A o O`, and the change commands `c C s S`, enter Insert; `Esc`/`Ctrl+[` leave.
 * - Replace: `R` overwrites text until `Esc`/`Ctrl+[`; `r{char}` replaces the character(s) under
 *   the cursor.
 * - Visual / VisualLine: `v` / `V`; `o` swaps the ends; `gv` reselects the last visual area.
 * - VisualBlock: `Ctrl+V`; a rectangular selection painted by the host. `I`/`A` insert or append
 *   on every selected line after the block edit; `>`/`<` indent or outdent the selected lines.
 * - OperatorPending: `d`, `c` and `y` wait for a motion or text object.
 * - CommandLine: `:` opens ex commands, `/` and `?` open literal search.
 *
 * @par Motion and counts
 * - `h j k l`, `Space`, `0 ^ $`, `w b e`, `gg`, `G`, `{n}G`; `{n}` repetitions of `gg`/`G` and
 *   of every motion or operator.
 * - `f t F T` search within the line for a character; `;` and `,` repeat or flip the last search.
 * - `%` jumps to the matching `()`, `[]` or `{}`.
 * - `H`, `M`, `L` jump to the top, middle or bottom visible line.
 * - `Ctrl+D`/`Ctrl+U` half-page, `Ctrl+F`/`Ctrl+B` page, `Ctrl+E`/`Ctrl+Y` line scroll;
 *   `zz`/`zt`/`zb` place the current line at the center/top/bottom.
 * - Arrow keys, Home/End and Return follow the corresponding logical motions.
 *
 * @par Operators, text objects and basic edits
 * - `d`/`c`/`y` take any motion, `%`, a find motion or a text object as their range, so
 *   `dw`, `de`, `d$`, `d0`, `dj`, `dk`, `dgg`, `dG`, `df,`, `diw`, `ci(`, etc. work.
 * - Linewise `dd`, `cc`, `yy`, and `D`, `C`, `Y`, `x`, `X`, `s`, `S`.
 * - Text objects: `iw`/`aw`, `i(`/`a(`, `i[`/`a[`, `i{`/`a{`, `i"`/`a"`, `i'`/`a'` (the
 *   bracketed forms also accept the closing bracket and `b` for parentheses).
 * - `p` puts a register after the cursor and `P` before it; `>>`/`<<` indent/outdent linewise; `J`
 *   joins lines; `za`/`zR`/`zM` toggle/fold all/unfold all.
 *
 * @par Registers
 * - The unnamed register mirrors the system clipboard. `"a`-`"z` are named; `"A`-`"Z` append;
 *   `"0` is the last yank; `"1`-`"9` is the delete ring (newest first); `"_` is the black hole;
 *   `"+`/`"*` read or write the system clipboard. A register prefix applies to the next
 *   yank/delete/put. Macro registers are separate from text registers.
 *
 * @par Repeat, undo and macros
 * - `.` repeats the last change. The last change is recorded as key strokes (the operator, its
 *   motion or text object, and any typed insert/replace input) and replayed through the normal
 *   editor path, including auto-pair and auto-indent. Visual-mode changes are not recorded.
 * - `u`/`Ctrl+R` undo and redo. An insert/change/replace session is grouped into one undo step,
 *   including the deletion of a change operator and visual-block `I`/`A`/`c`.
 * - `q{a-z}` records a macro, `q` stops, `@{a-z}` executes it, `@@` repeats the last macro, and
 *   a count repeats it. Macros record key events and replay them through the normal editor path;
 *   command-line input is not recorded. Macro registers are per editor and in memory.
 *
 * @par Search and command line
 * - `/`, `?`, `n`, `N` drive the editor's find controller with a literal pattern; `*`/`#`
 *   search the word under the cursor with whole-word matching, `g*`/`g#` without it.
 * - `:` commands: `:{n}`/`{$}`/`:range` jumps; `:w`, `:w {file}`, `:saveas`, `:sav`;
 *   `:q`, `:q!`, `:wq`, `:x`; `:e`, `:e!`, `:e {file}`, `:edit`, and their `!` forms;
 *   `:noh`/`:nohlsearch`; `:s`/`:%s`/`:range s` with `QRegularExpression`, `&`, `\1`-`\9`,
 *   `\n`, and `i`/`g` flags; `:d`, `:t`/`:copy`, `:m`/`:move`, `:g`/`:v` (with `d` or `/s`
 *   subcommands), `:normal`/`:normal!` (linewise `A`, `I`, `dd`, `x`, `>>`, `<<`).
 * - Addresses are `%`, `.`, `$`, `{n}`, `{n}+N`/`-N` and `'<,'>`; named marks and `/pat/`
 *   addresses are not supported.
 * - The command line is a bottom row; `Esc` cancels, Enter submits, Up/Down walk separate ex and
 *   search histories persisted in `gusu/vim/exHistory` and `gusu/vim/searchHistory`. Tab completes
 *   the path argument of `:e`/`:edit`/`:saveas`/`:sav`/`:w`.
 * - `:set`, `:help`, `:terminal`, `:!`, Vimscript and arbitrary `:normal` keystrokes are not
 *   provided.
 *
 * @par Marks and jumps
 * - `m{a-z}` sets a mark, `'{a-z}`/`` `{a-z} `` jump linewise/by position, `''`/`` `` `` jump to
 *   the previous position, and `Ctrl+O`/`Ctrl+I` walk the jump list. Marks are in-memory offsets
 *   and do not follow edits or persist.
 *
 * @par Mechanisms
 * - A count collects in Normal/Visual and multiplies the next motion or operator. Motions produce
 *   a char/line/block range; each operator applies it in one undo block, with `cw` following Vim's
 *   word-change rule and `yy`/`dd`/`cc` being linewise.
 * - Normal, Visual, VisualLine, VisualBlock and OperatorPending draw the inverted block cursor
 *   over the character under the caret; Insert, Replace and CommandLine keep the native caret.
 *   The host paints a decorated rectangular selection for VisualBlock.
 * - Insert/change/replace sessions use a document snapshot and undo-step count rather than a
 *   long-lived open edit block, so `u` restores the whole session and its start position.
 * - The host supplies folding, scrolling, indentation, block selection, opening auto-indented
 *   lines, save/reload/close, the command-line widget, search and the status label. Normal-mode
 *   keys never open completion; while the completion popup is visible it keeps priority over
 *   Enter/Tab/Up/Down/Esc. `Ctrl+S`, `Ctrl+H`, `Ctrl+Shift+...`, Alt chords and window commands
 *   continue to reach their global actions; `Ctrl+D/U/F/B/E/Y`, `Ctrl+R`, `Ctrl+O/I` and `Ctrl+V`
 *   are selected per mode, and `Ctrl+F` is also gusu's Find shortcut (the window action may win in
 *   Normal mode). See `docs/vim-mode-design.md` for the per-mode conflict table.
 */
class GUSU_EXPORT SuVimMode
{
public:
    enum class Mode
    {
        Normal,
        Insert,
        Visual,
        VisualLine,
        VisualBlock,
        Replace,
        OperatorPending,
        CommandLine
    };

    explicit SuVimMode(SuVimHost* host);
    ~SuVimMode();

    /// Consumes @p event when the current mode owns it; false lets the editor handle it.
    bool handleKey(QKeyEvent* event);

    Mode mode() const;

    /// The status-bar text (`NORMAL`, `INSERT`, `OPERATOR`, ...).
    QString modeLabel() const;

    /// Returns to Normal and drops a pending count/operator/text object/command line.
    void reset();

    /// Called by the host's command-line field on Enter.
    void submitCommandLine(QChar prefix, const QString& text);

    /// Called by the host when the command line is cancelled with Esc.
    void cancelCommandLine();

private:
    SuVimModePrivate* impl;
};

QT_END_NAMESPACE
