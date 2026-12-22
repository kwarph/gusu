// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextTypes.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCmakeArgument
 * @brief One argument of a CMake command, with its range in the source text.
 *
 * @details Positions are UTF-16 offsets into the parsed text, the coordinates SuTextEdit uses
 * (the document stores LF only, so CRLF input is normalized before parsing). @c text keeps the
 * quotes and escapes, @c value is the unescaped value, which is what a source-list comparison
 * needs.
 */
struct SuCmakeArgument
{
    enum class Kind
    {
        Unquoted,
        Quoted,
        Bracket,
        Continuation ///< A lone `\` at the end of a line.
    };

    Kind kind { Kind::Unquoted };
    QString text;
    QString value;
    int start { 0 };
    int end { 0 };
    int line { 0 };
    bool isVariable { false }; ///< `${...}`, `$ENV{...}`, `$CACHE{...}` or `@VAR@`
};

/**
 * @struct SuCmakeCommand
 * @brief One CMake command invocation and its argument spans.
 *
 * @details Both `(`/`)` are recorded: they are siblings of the argument list in the grammar, so
 * an edit must locate them instead of assuming the list includes them. @c blockEnd is the end of
 * the enclosing `function_def`/`macro_def` wrapper when there is one, so the Outline can cover
 * the whole definition.
 */
struct SuCmakeCommand
{
    QString name;
    int start { 0 };
    int end { 0 };
    int openParen { -1 };
    int closeParen { -1 };
    int blockEnd { -1 };
    QList<SuCmakeArgument> arguments;
    QList<SuCmakeArgument> comments; ///< Comments inside the argument list.
};

/**
 * @struct SuCmakeSourceList
 * @brief One run of source arguments that belongs to one target.
 *
 * @details `add_executable`/`add_library` (and Qt's `qt_add_executable`/`qt_add_library`/
 * `qt_add_plugin` wrappers, with or without the `qt6_` prefix) produce one list. `target_sources`
 * produces one list for its plain arguments and one per `FILE_SET ... FILES ...` block, so a
 * header can be added to the header file set instead of the plain list. @c anchorEnd is where an
 * insertion happens and @c nextStart is the token that follows the run (another argument, a
 * comment or the closing parenthesis), which decides whether the new argument joins the line or
 * gets its own.
 */
struct SuCmakeSourceList
{
    enum class Kind
    {
        AddCommand,
        TargetSources
    };

    Kind kind { Kind::AddCommand };
    QString command;
    QString targetName; ///< Resolved literal target; empty when the command does not name one.
    bool targetIsLiteral { false };
    QString visibility;  ///< PUBLIC/PRIVATE/INTERFACE for target_sources.
    QString fileSetName; ///< FILE_SET name, empty when the list is not a file set.
    bool fileSetIsHeaders { false };
    QList<SuCmakeArgument> sources;         ///< Literal, non-keyword arguments of this run.
    QList<SuCmakeArgument> baseDirectories; ///< Literal BASE_DIRS values of a FILE_SET run.
    int anchorStart { 0 };                  ///< Start of the first source argument.
    int anchorEnd { 0 };                    ///< End of the last source argument (insertion anchor).
    int nextStart { 0 };                    ///< Start of the token after the run.
    int commandIndex { -1 };
};

/**
 * @struct SuCmakeReference
 * @brief A path-like argument under a document offset (Ctrl+click / Go to Definition).
 *
 * @details @c value is the literal argument text as written (quotes removed, no variable
 * expansion). The caller resolves it against the build file's directory; @c kind tells whether
 * the argument names a file or a directory (only `add_subdirectory` does).
 */
struct SuCmakeReference
{
    enum class Kind
    {
        File,
        Directory
    };

    Kind kind { Kind::File };
    QString value;
    int start { 0 };
    int end { 0 };
};

/**
 * @struct SuCmakeEditPlan
 * @brief The edits one model operation produces, or the reason it refuses.
 */
struct SuCmakeEditPlan
{
    QList<SuTextEdit> edits;
    QString refusal; ///< Translated reason; empty when the plan is applicable.

    bool ok() const
    {
        return refusal.isEmpty();
    }
};

/**
 * @class SuCmakeFileModel
 * @brief A parsed CMake build file: commands, source lists and text-level edit planning.
 *
 * @details The model is pure text and never touches the disk. It exists for two consumers that
 * must agree: the CMake editor's Outline (functions, macros and targets) and the project build
 * file synchronizer (docs/project-cmake-sync-design.md). Parsing uses the vendored
 * tree-sitter-cmake grammar through SuSyntaxTree, so UTF-16 offsets are computed once, here.
 *
 * A file whose tree contains any ERROR or MISSING node is still scanned for commands, but every
 * planning call refuses: an edit must not be spliced into text the grammar could not understand.
 */
class SuCmakeFileModel
{
public:
    /// Parses @p text (LF newlines). Never throws: an unparsable text yields hasErrors().
    explicit SuCmakeFileModel(const QString& text);

    /// The parsed text.
    const QString& text() const;
    /// False only when the parser or the grammar is unavailable.
    bool isParsed() const;
    /// True when the tree has an ERROR or MISSING node, or the text could not be parsed.
    bool hasErrors() const;

    /// Every command, in source order.
    const QList<SuCmakeCommand>& commands() const;

    /// Every command that lists sources for a target.
    const QList<SuCmakeSourceList>& sourceLists() const;

    /// Distinct resolved target names, in first-appearance order.
    QStringList targetNames() const;

    /// Commands whose name is @p name.
    QList<SuCmakeCommand> commandsNamed(const QString& name) const;

    /**
     * @brief The path-like reference at UTF-16 @p offset, or nullopt.
     * @details A reference is a literal source/header argument of `add_executable`,
     * `add_library`, their Qt wrappers (`qt_add_executable`/`qt_add_library`/`qt_add_plugin`)
     * or `target_sources`, the directory of `add_subdirectory`, or the path of `include`.
     * Target names, keywords, keyword values (`qt_add_plugin(CLASS_NAME Foo)`), variables and
     * comments are not references.
     */
    std::optional<SuCmakeReference> referenceAt(int offset) const;

    /// The literal value of a same-file `set(<name> <value>)`, or an empty string.
    QString literalVariable(const QString& name) const;

    /// Resolves @p argument to a literal: an unquoted value, or `${VAR}` through the same-file
    /// `set()` table. Empty when it cannot be resolved.
    QString resolveLiteral(const SuCmakeArgument& argument) const;

    /// The 0-based line/character range of a UTF-16 @p start/@p length span.
    SuRange rangeFor(int start, int length) const;

    /**
     * @brief Applies @p edits to a copy of text() and returns the result.
     * @details Edits are resolved against this text, applied right-to-left and checked against
     * their @c expected text, exactly like SuDocument::applyTextEdits(). Returns nullopt when an
     * edit is stale or overlaps another one. The synchronizer uses it to verify a plan before
     * anything is written.
     */
    std::optional<QString> textAfterEdits(const QList<SuTextEdit>& edits) const;

    /// True when @p path is a source file the synchronizer lists (compilable or header).
    static bool isSourcePath(const QString& path);
    /// True when @p path is a header suffix.
    static bool isHeaderPath(const QString& path);
    /// The argument text for @p path: quoted only when CMake needs it.
    static QString argumentFor(const QString& path);

    // --- Planning -----------------------------------------------------------------------

    /// Inserts @p value into @p list after the last source in the same directory (or at the end
    /// when no directory entry exists), keeping the current layout.
    SuCmakeEditPlan planAdd(const SuCmakeSourceList& list, const QString& value) const;

    /// Removes every literal occurrence of @p value from @p list.
    SuCmakeEditPlan planRemove(const SuCmakeSourceList& list, const QString& value) const;

    /// Replaces every literal occurrence of @p oldValue in @p list with @p newValue.
    SuCmakeEditPlan planReplace(const SuCmakeSourceList& list, const QString& oldValue, const QString& newValue) const;

    /// Replaces every literal occurrence of @p oldValue among @p arguments; used for a
    /// directory move that has to rename a FILE_SET's BASE_DIRS value.
    SuCmakeEditPlan planReplaceArguments(const QList<SuCmakeArgument>& arguments,
                                         const QString& oldValue,
                                         const QString& newValue) const;

    /// Renames the directory argument of an `add_subdirectory` command.
    SuCmakeEditPlan planRenameSubdirectory(const SuCmakeCommand& command, const QString& newValue) const;

private:
    void parse();
    void collectCommands();
    void buildSourceLists();
    void buildVariables();
    QString indentationOfLine(int offset) const;
    int lineOf(int offset) const;

    QString mText;
    QVector<int> mLineStarts;
    QList<SuCmakeCommand> mCommands;
    QList<SuCmakeSourceList> mSourceLists;
    QHash<QString, QString> mVariables;
    bool mParsed { false };
    bool mHasErrors { true };
};

QT_END_NAMESPACE
