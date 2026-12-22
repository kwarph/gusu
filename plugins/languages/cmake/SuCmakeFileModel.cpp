// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeFileModel.h"

#include "SuSyntaxTree.h"

#include <QDir>
#include <QFileInfo>
#include <QPair>
#include <QRegularExpression>

#include <tree_sitter/api.h>

#include <algorithm>

extern "C" const TSLanguage* tree_sitter_cmake(void);

QT_BEGIN_NAMESPACE

namespace
{

const QStringList& listKeywords()
{
    // Keywords that appear inside the commands this model edits. None of them is a source file.
    static const QStringList keywords {
        QStringLiteral("public"),
        QStringLiteral("private"),
        QStringLiteral("interface"),
        QStringLiteral("file_set"),
        QStringLiteral("type"),
        QStringLiteral("headers"),
        QStringLiteral("base_dirs"),
        QStringLiteral("files"),
        QStringLiteral("shared"),
        QStringLiteral("static"),
        QStringLiteral("module"),
        QStringLiteral("object"),
        QStringLiteral("unknown"),
        QStringLiteral("alias"),
        QStringLiteral("imported"),
        QStringLiteral("global"),
        QStringLiteral("win32"),
        QStringLiteral("macosx_bundle"),
        QStringLiteral("exclude_from_all"),
        QStringLiteral("manual_finalization"),
        QStringLiteral("no_unicode"),
    };
    return keywords;
}

bool isListKeyword(const QString& value)
{
    return listKeywords().contains(value.toLower());
}

/// Keywords of the Qt target commands whose next argument is a value (a class or output name),
/// never a source file.
bool isKeywordWithValue(const QString& value)
{
    static const QStringList keywords {
        QStringLiteral("class_name"),
        QStringLiteral("output_name"),
        QStringLiteral("output_targets"),
        QStringLiteral("plugin_type"),
    };
    return keywords.contains(value.toLower());
}

/// Commands that create a target and list its literal sources inline: CMake's
/// `add_executable`/`add_library` and Qt's wrappers for executables, libraries and plugins. The
/// wrappers take the same source arguments and add platform/deployment handling around them, so
/// the model treats them exactly like the commands they call; the `qt6_` spelling is accepted too.
bool isAddTargetCommand(const QString& name)
{
    static const QStringList commands {
        QStringLiteral("add_executable"),  QStringLiteral("add_library"),    QStringLiteral("qt_add_executable"),
        QStringLiteral("qt_add_library"),  QStringLiteral("qt_add_plugin"),  QStringLiteral("qt6_add_executable"),
        QStringLiteral("qt6_add_library"), QStringLiteral("qt6_add_plugin"),
    };
    return commands.contains(name.toLower());
}

QString textRange(const QString& text, int start, int end)
{
    if (start < 0 || end <= start || start >= text.size())
    {
        return {};
    }
    return text.mid(start, end - start);
}

QString unquoteQuoted(const QString& raw)
{
    if (raw.size() < 2)
    {
        return raw;
    }
    QString value;
    for (int i = 1; i < raw.size() - 1; ++i)
    {
        const QChar character = raw.at(i);
        if (character == QLatin1Char('\\') && i + 1 < raw.size() - 1)
        {
            value += raw.at(++i);
            continue;
        }
        value += character;
    }
    return value;
}

bool hasVariableChild(TSNode node)
{
    const uint32_t count = ts_node_named_child_count(node);
    for (uint32_t i = 0; i < count; ++i)
    {
        const QByteArray type = ts_node_type(ts_node_named_child(node, i));
        if (type == "variable_ref")
        {
            return true;
        }
    }
    return false;
}

} // namespace

SuCmakeFileModel::SuCmakeFileModel(const QString& text) :
    mText { text }
{
    parse();
}

void SuCmakeFileModel::parse()
{
    mParsed = false;
    mHasErrors = true;
    mCommands.clear();
    mSourceLists.clear();
    mVariables.clear();
    mLineStarts.clear();
    mLineStarts.append(0);
    for (int i = 0; i < mText.size(); ++i)
    {
        if (mText.at(i) == QLatin1Char('\n'))
        {
            mLineStarts.append(i + 1);
        }
    }

    SuSyntaxTree tree { tree_sitter_cmake() };
    if (!tree.isAvailable())
    {
        return;
    }
    // No size cap: the model runs on demand for one file, never on the typing path.
    if (!tree.reset(mText, -1))
    {
        return;
    }
    const TSTree* raw = tree.tree();
    if (!raw)
    {
        return;
    }
    mParsed = true;
    const TSNode root = ts_tree_root_node(raw);
    mHasErrors = ts_node_has_error(root);

    // Commands are collected with a cursor walk; the wrappers a function/macro definition lives
    // in are recorded so the Outline covers the whole definition.
    QList<QPair<int, int>> blockRanges;
    TSTreeCursor cursor = ts_tree_cursor_new(root);
    bool walked = true;
    while (walked)
    {
        const TSNode node = ts_tree_cursor_current_node(&cursor);
        const QByteArray type = ts_node_type(node);
        if (type == "function_def" || type == "macro_def" || type == "block_def")
        {
            blockRanges.append({ tree.utf16PositionFromByte(ts_node_start_byte(node)),
                                 tree.utf16PositionFromByte(ts_node_end_byte(node)) });
        }
        if (type == "normal_command" || type == "function_command" || type == "macro_command")
        {
            SuCmakeCommand command;
            command.start = tree.utf16PositionFromByte(ts_node_start_byte(node));
            command.end = tree.utf16PositionFromByte(ts_node_end_byte(node));

            QString name;
            const uint32_t childCount = ts_node_child_count(node);
            for (uint32_t i = 0; i < childCount; ++i)
            {
                const TSNode child = ts_node_child(node, i);
                const QByteArray childType = ts_node_type(child);
                if (childType == "argument_list")
                {
                    const uint32_t listCount = ts_node_child_count(child);
                    for (uint32_t j = 0; j < listCount; ++j)
                    {
                        const TSNode item = ts_node_child(child, j);
                        const QByteArray itemType = ts_node_type(item);
                        if (itemType == "argument")
                        {
                            if (ts_node_named_child_count(item) == 0)
                            {
                                continue;
                            }
                            const TSNode inner = ts_node_named_child(item, 0);
                            SuCmakeArgument argument;
                            argument.start = tree.utf16PositionFromByte(ts_node_start_byte(item));
                            argument.end = tree.utf16PositionFromByte(ts_node_end_byte(item));
                            argument.line = lineOf(argument.start);
                            argument.text = textRange(mText, argument.start, argument.end);
                            const QByteArray innerType = ts_node_type(inner);
                            if (innerType == "unquoted_argument")
                            {
                                argument.kind = SuCmakeArgument::Kind::Unquoted;
                                argument.value = argument.text;
                                argument.isVariable =
                                    hasVariableChild(inner) || argument.value.contains(QLatin1String("${"));
                                if (argument.text == QLatin1String("\\"))
                                {
                                    argument.kind = SuCmakeArgument::Kind::Continuation;
                                }
                            }
                            else if (innerType == "quoted_argument")
                            {
                                argument.kind = SuCmakeArgument::Kind::Quoted;
                                argument.value = unquoteQuoted(argument.text);
                                argument.isVariable =
                                    argument.value.contains(QLatin1String("${")) || hasVariableChild(inner);
                            }
                            else if (innerType == "bracket_argument")
                            {
                                argument.kind = SuCmakeArgument::Kind::Bracket;
                                const uint32_t innerCount = ts_node_named_child_count(inner);
                                for (uint32_t k = 0; k < innerCount; ++k)
                                {
                                    const TSNode part = ts_node_named_child(inner, k);
                                    const QByteArray partType = ts_node_type(part);
                                    if (partType == "bracket_argument_content")
                                    {
                                        const int start = tree.utf16PositionFromByte(ts_node_start_byte(part));
                                        const int end = tree.utf16PositionFromByte(ts_node_end_byte(part));
                                        argument.value = textRange(mText, start, end);
                                        break;
                                    }
                                }
                            }
                            command.arguments.append(argument);
                        }
                        else if (itemType == "line_comment" || itemType == "bracket_comment")
                        {
                            SuCmakeArgument comment;
                            comment.start = tree.utf16PositionFromByte(ts_node_start_byte(item));
                            comment.end = tree.utf16PositionFromByte(ts_node_end_byte(item));
                            comment.line = lineOf(comment.start);
                            comment.text = textRange(mText, comment.start, comment.end);
                            command.comments.append(comment);
                        }
                    }
                }
                else if (childType == "(")
                {
                    command.openParen = tree.utf16PositionFromByte(ts_node_start_byte(child));
                }
                else if (childType == ")")
                {
                    command.closeParen = tree.utf16PositionFromByte(ts_node_start_byte(child));
                }
                else if (childType == "identifier")
                {
                    name = textRange(mText, tree.utf16PositionFromByte(ts_node_start_byte(child)),
                                     tree.utf16PositionFromByte(ts_node_end_byte(child)));
                }
                else if (childType == "function" || childType == "macro")
                {
                    name = QString::fromLatin1(childType);
                }
            }
            command.name = name;
            mCommands.append(command);
        }

        if (ts_tree_cursor_goto_first_child(&cursor))
        {
            continue;
        }
        while (!ts_tree_cursor_goto_next_sibling(&cursor))
        {
            if (!ts_tree_cursor_goto_parent(&cursor))
            {
                walked = false;
                break;
            }
        }
    }
    ts_tree_cursor_delete(&cursor);

    // Attach the enclosing definition range to its command (smallest wrapper wins).
    for (SuCmakeCommand& command : mCommands)
    {
        if (command.name != QLatin1String("function") && command.name != QLatin1String("macro"))
        {
            continue;
        }
        int bestStart = -1;
        int bestEnd = -1;
        for (const auto& range : blockRanges)
        {
            if (range.first > command.start || command.start >= range.second)
            {
                continue;
            }
            if (bestStart < 0 || range.second - range.first < bestEnd - bestStart)
            {
                bestStart = range.first;
                bestEnd = range.second;
            }
        }
        command.blockEnd = bestEnd;
    }

    buildVariables();
    buildSourceLists();
}

void SuCmakeFileModel::buildVariables()
{
    for (const SuCmakeCommand& command : mCommands)
    {
        if (command.name.compare(QLatin1String("set"), Qt::CaseInsensitive) != 0 || command.arguments.size() != 2)
        {
            continue;
        }
        const SuCmakeArgument& name = command.arguments.at(0);
        const SuCmakeArgument& value = command.arguments.at(1);
        if (name.isVariable || value.isVariable || name.value.isEmpty())
        {
            continue;
        }
        mVariables.insert(name.value, value.value);
    }
}

void SuCmakeFileModel::buildSourceLists()
{
    for (int index = 0; index < mCommands.size(); ++index)
    {
        const SuCmakeCommand& command = mCommands.at(index);
        const QString commandName = command.name.toLower();
        const bool isAddCommand = isAddTargetCommand(commandName);
        const bool isTargetSources = commandName == QLatin1String("target_sources");
        if (!isAddCommand && !isTargetSources)
        {
            continue;
        }
        if (command.arguments.isEmpty() || command.closeParen < 0)
        {
            continue;
        }

        const SuCmakeArgument& targetArgument = command.arguments.first();
        const QString targetName = resolveLiteral(targetArgument);

        // The token after an offset: the next argument or comment, else the closing paren.
        const auto nextTokenStart = [&command, this](int afterOffset)
        {
            int next = command.closeParen;
            for (const SuCmakeArgument& argument : command.arguments)
            {
                if (argument.start >= afterOffset)
                {
                    next = std::min(next, argument.start);
                    break;
                }
            }
            for (const SuCmakeArgument& comment : command.comments)
            {
                if (comment.start >= afterOffset)
                {
                    next = std::min(next, comment.start);
                }
            }
            return next;
        };

        if (isAddCommand)
        {
            SuCmakeSourceList list;
            list.kind = SuCmakeSourceList::Kind::AddCommand;
            list.command = command.name;
            list.targetName = targetName;
            list.targetIsLiteral = !targetName.isEmpty();
            list.commandIndex = index;

            QList<int> runArguments;
            for (int i = 1; i < command.arguments.size(); ++i)
            {
                runArguments.append(i);
                const SuCmakeArgument& argument = command.arguments.at(i);
                if (argument.kind == SuCmakeArgument::Kind::Continuation)
                {
                    continue;
                }
                if (isKeywordWithValue(argument.value) && i + 1 < command.arguments.size())
                {
                    // qt_add_plugin(CLASS_NAME Foo): Foo is a name, not a source file.
                    runArguments.append(++i);
                    continue;
                }
                if (argument.isVariable || isListKeyword(argument.value))
                {
                    continue;
                }
                list.sources.append(argument);
            }
            if (list.sources.isEmpty())
            {
                // Anchor after the command's last argument so a multiline list stays multiline.
                list.anchorStart =
                    runArguments.isEmpty() ? command.closeParen : command.arguments.at(runArguments.last()).start;
                list.anchorEnd =
                    runArguments.isEmpty() ? command.closeParen : command.arguments.at(runArguments.last()).end;
            }
            else
            {
                list.anchorStart = list.sources.first().start;
                list.anchorEnd = list.sources.last().end;
            }
            list.nextStart = nextTokenStart(list.anchorEnd);
            mSourceLists.append(list);
            continue;
        }

        // target_sources: one plain run before the first FILE_SET, one run per file set.
        struct Run
        {
            QString fileSetName;
            bool headers { false };
            bool isFileSet { false };
            QList<int> arguments;
            QList<int> sources;
            QList<SuCmakeArgument> baseDirectories;
        };
        QList<Run> runs;
        Run plain;
        Run current;
        bool inFileSet = false;
        QString visibility;
        enum class Mode
        {
            Plain,
            Files,
            BaseDirs,
            Meta
        } mode = Mode::Plain;

        for (int i = 1; i < command.arguments.size(); ++i)
        {
            const SuCmakeArgument& argument = command.arguments.at(i);
            const QString lower = argument.value.toLower();
            if (lower == QLatin1String("file_set"))
            {
                if (inFileSet)
                {
                    runs.append(current);
                }
                current = Run {};
                current.isFileSet = true;
                inFileSet = true;
                mode = Mode::Meta;
                if (i + 1 < command.arguments.size())
                {
                    current.fileSetName = command.arguments.at(++i).value;
                }
                continue;
            }
            if (lower == QLatin1String("type"))
            {
                mode = Mode::Meta;
                if (i + 1 < command.arguments.size())
                {
                    current.headers = command.arguments.at(i + 1).value.toLower() == QLatin1String("headers");
                    ++i;
                }
                continue;
            }
            if (lower == QLatin1String("base_dirs"))
            {
                mode = Mode::BaseDirs;
                continue;
            }
            if (lower == QLatin1String("files"))
            {
                mode = Mode::Files;
                current.arguments.append(i);
                continue;
            }
            if (lower == QLatin1String("public") || lower == QLatin1String("private") ||
                lower == QLatin1String("interface"))
            {
                visibility = argument.value.toUpper();
                continue;
            }
            if (isListKeyword(lower))
            {
                continue;
            }
            if (!inFileSet)
            {
                plain.arguments.append(i);
                if (argument.kind != SuCmakeArgument::Kind::Continuation && !argument.isVariable)
                {
                    plain.sources.append(i);
                }
                continue;
            }
            current.arguments.append(i);
            if (argument.kind == SuCmakeArgument::Kind::Continuation || argument.isVariable)
            {
                continue;
            }
            if (mode == Mode::Files)
            {
                current.sources.append(i);
            }
            else if (mode == Mode::BaseDirs)
            {
                current.baseDirectories.append(argument);
            }
        }
        if (inFileSet)
        {
            runs.append(current);
        }
        if (!plain.arguments.isEmpty())
        {
            runs.prepend(plain);
        }

        for (const Run& run : runs)
        {
            SuCmakeSourceList list;
            list.kind = SuCmakeSourceList::Kind::TargetSources;
            list.command = command.name;
            list.targetName = targetName;
            list.targetIsLiteral = !targetName.isEmpty();
            list.visibility = visibility;
            list.fileSetName = run.fileSetName;
            list.fileSetIsHeaders = run.headers;
            list.commandIndex = index;
            for (int sourceIndex : run.sources)
            {
                list.sources.append(command.arguments.at(sourceIndex));
            }
            list.baseDirectories = run.baseDirectories;
            const int anchorIndex =
                run.sources.isEmpty() ? (run.arguments.isEmpty() ? -1 : run.arguments.last()) : run.sources.last();
            list.anchorStart = anchorIndex >= 0 ? command.arguments.at(anchorIndex).start : command.closeParen;
            list.anchorEnd = anchorIndex >= 0 ? command.arguments.at(anchorIndex).end : command.closeParen;
            list.nextStart = nextTokenStart(list.anchorEnd);
            mSourceLists.append(list);
        }
    }
}

const QString& SuCmakeFileModel::text() const
{
    return mText;
}

int SuCmakeFileModel::lineOf(int offset) const
{
    if (mLineStarts.isEmpty())
    {
        return 0;
    }

    const int clamped = qBound(0, offset, static_cast<int>(mText.size()));
    const auto it = std::upper_bound(mLineStarts.cbegin(), mLineStarts.cend(), clamped);
    return qMax(0, static_cast<int>(it - mLineStarts.cbegin()) - 1);
}

bool SuCmakeFileModel::isParsed() const
{
    return mParsed;
}

bool SuCmakeFileModel::hasErrors() const
{
    return mHasErrors;
}

const QList<SuCmakeCommand>& SuCmakeFileModel::commands() const
{
    return mCommands;
}

const QList<SuCmakeSourceList>& SuCmakeFileModel::sourceLists() const
{
    return mSourceLists;
}

QStringList SuCmakeFileModel::targetNames() const
{
    QStringList names;
    for (const SuCmakeSourceList& list : mSourceLists)
    {
        if (!list.targetName.isEmpty() && !names.contains(list.targetName))
        {
            names.append(list.targetName);
        }
    }
    return names;
}

QList<SuCmakeCommand> SuCmakeFileModel::commandsNamed(const QString& name) const
{
    QList<SuCmakeCommand> result;
    for (const SuCmakeCommand& command : mCommands)
    {
        if (command.name.compare(name, Qt::CaseInsensitive) == 0)
        {
            result.append(command);
        }
    }
    return result;
}

std::optional<SuCmakeReference> SuCmakeFileModel::referenceAt(int offset) const
{
    for (const SuCmakeCommand& command : mCommands)
    {
        if (offset < command.start || offset >= command.end)
        {
            continue;
        }
        const QString name = command.name.toLower();
        const bool sourceCommand = isAddTargetCommand(name) || name == QLatin1String("target_sources");
        const bool subdirectory = name == QLatin1String("add_subdirectory");
        const bool include = name == QLatin1String("include");
        if (!sourceCommand && !subdirectory && !include)
        {
            continue;
        }
        for (int index = 0; index < command.arguments.size(); ++index)
        {
            const SuCmakeArgument& argument = command.arguments.at(index);
            if (offset < argument.start || offset >= argument.end)
            {
                continue;
            }
            if (argument.isVariable || argument.kind == SuCmakeArgument::Kind::Continuation)
            {
                return std::nullopt;
            }
            if (sourceCommand)
            {
                // The first argument is the target, the rest are keywords and files; a keyword's
                // own value (qt_add_plugin(CLASS_NAME Foo)) is not a path either.
                const bool valueOfKeyword = index > 0 && isKeywordWithValue(command.arguments.at(index - 1).value);
                if (index == 0 || isListKeyword(argument.value) || isKeywordWithValue(argument.value) || valueOfKeyword)
                {
                    return std::nullopt;
                }
                return SuCmakeReference { SuCmakeReference::Kind::File, argument.value, argument.start, argument.end };
            }
            if (subdirectory)
            {
                if (index != 0)
                {
                    return std::nullopt;
                }
                return SuCmakeReference { SuCmakeReference::Kind::Directory, argument.value, argument.start,
                                          argument.end };
            }
            if (index != 0)
            {
                return std::nullopt;
            }
            return SuCmakeReference { SuCmakeReference::Kind::File, argument.value, argument.start, argument.end };
        }
        return std::nullopt;
    }
    return std::nullopt;
}

QString SuCmakeFileModel::literalVariable(const QString& name) const
{
    return mVariables.value(name);
}

QString SuCmakeFileModel::resolveLiteral(const SuCmakeArgument& argument) const
{
    if (!argument.isVariable)
    {
        return argument.value;
    }
    static const QRegularExpression variablePattern { QStringLiteral("^\\$\\{([A-Za-z0-9_]+)\\}$") };
    const QRegularExpressionMatch match = variablePattern.match(argument.value);
    if (!match.hasMatch())
    {
        return {};
    }
    return mVariables.value(match.captured(1));
}

SuRange SuCmakeFileModel::rangeFor(int start, int length) const
{
    SuRange range;
    const int begin = qBound(0, start, static_cast<int>(mText.size()));
    const int end = qBound(begin, begin + qMax(0, length), static_cast<int>(mText.size()));
    range.start.line = lineOf(begin);
    range.start.character = begin - mLineStarts.value(range.start.line);
    range.end.line = lineOf(end);
    range.end.character = end - mLineStarts.value(range.end.line);
    return range;
}

std::optional<QString> SuCmakeFileModel::textAfterEdits(const QList<SuTextEdit>& edits) const
{
    struct Resolved
    {
        int start { 0 };
        int end { 0 };
        const SuTextEdit* edit { nullptr };
    };

    const auto offsetFor = [this](const SuTextPosition& position)
    {
        int line = 0;
        int offset = 0;
        while (offset < mText.size() && line < position.line)
        {
            if (mText.at(offset) == QLatin1Char('\n'))
            {
                ++line;
            }
            ++offset;
        }
        if (line != position.line)
        {
            return -1;
        }
        return static_cast<int>(qMin<int>(mText.size(), offset + qMax(0, position.character)));
    };

    QList<Resolved> resolved;
    for (const SuTextEdit& edit : edits)
    {
        const int start = offsetFor(edit.range.start);
        const int end = offsetFor(edit.range.end);
        if (start < 0 || end < start)
        {
            return std::nullopt;
        }
        resolved.append({ start, end, &edit });
    }
    std::sort(resolved.begin(), resolved.end(), [](const Resolved& left, const Resolved& right)
    {
        return left.start != right.start ? left.start > right.start : left.end > right.end;
    });

    QString result = mText;
    int nextStart = result.size();
    for (const Resolved& item : resolved)
    {
        if (item.end > nextStart)
        {
            return std::nullopt;
        }
        if (result.mid(item.start, item.end - item.start) != item.edit->expected)
        {
            return std::nullopt;
        }
        result.replace(item.start, item.end - item.start, item.edit->replacement);
        nextStart = item.start;
    }
    return result;
}

bool SuCmakeFileModel::isSourcePath(const QString& path)
{
    static const QStringList sources { QStringLiteral("c"),   QStringLiteral("cc"),  QStringLiteral("cpp"),
                                       QStringLiteral("cxx"), QStringLiteral("c++"), QStringLiteral("m"),
                                       QStringLiteral("mm"),  QStringLiteral("cu") };
    return isHeaderPath(path) || sources.contains(QFileInfo { path }.suffix().toLower());
}

bool SuCmakeFileModel::isHeaderPath(const QString& path)
{
    static const QStringList headers { QStringLiteral("h"),   QStringLiteral("hh"),  QStringLiteral("hpp"),
                                       QStringLiteral("hxx"), QStringLiteral("h++"), QStringLiteral("inl"),
                                       QStringLiteral("ipp"), QStringLiteral("tpp"), QStringLiteral("cuh") };
    return headers.contains(QFileInfo { path }.suffix().toLower());
}

QString SuCmakeFileModel::argumentFor(const QString& path)
{
    static const QRegularExpression needsQuotes { QStringLiteral("[\\s#();\"\\\\]") };
    const QString normalized = QString { path }.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!needsQuotes.match(normalized).hasMatch())
    {
        return normalized;
    }
    QString escaped = normalized;
    escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

namespace
{
bool samePath(const QString& left, const QString& right)
{
    const auto normalize = [](QString value)
    {
        value.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (value.contains(QLatin1String("${")) || value.contains(QLatin1Char('$')))
        {
            return value;
        }
        return QDir::cleanPath(value);
    };
    return normalize(left) == normalize(right);
}

QString pathDirectory(const QString& path)
{
    QString normalized = path;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.contains(QLatin1Char('$')))
    {
        return normalized;
    }
    normalized = QDir::cleanPath(normalized);
    const int slash = normalized.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : normalized.left(slash);
}
} // namespace

QString SuCmakeFileModel::indentationOfLine(int offset) const
{
    int lineStart = qBound(0, offset, static_cast<int>(mText.size()));
    while (lineStart > 0 && mText.at(lineStart - 1) != QLatin1Char('\n'))
    {
        --lineStart;
    }
    QString indentation;
    for (int i = lineStart; i < mText.size() && (mText.at(i) == QLatin1Char(' ') || mText.at(i) == QLatin1Char('\t'));
         ++i)
    {
        indentation += mText.at(i);
    }
    return indentation;
}

SuCmakeEditPlan SuCmakeFileModel::planAdd(const SuCmakeSourceList& list, const QString& value) const
{
    SuCmakeEditPlan plan;
    if (hasErrors())
    {
        plan.refusal = QStringLiteral("The file has a syntax error; it was not modified.");
        return plan;
    }
    if (value.isEmpty())
    {
        plan.refusal = QStringLiteral("An empty source path cannot be added.");
        return plan;
    }
    for (const SuCmakeArgument& source : list.sources)
    {
        if (samePath(source.value, value))
        {
            return plan; // Already listed: idempotent no-op.
        }
    }

    if (list.commandIndex < 0 || list.commandIndex >= mCommands.size())
    {
        plan.refusal = QStringLiteral("The command of this source list is unknown.");
        return plan;
    }
    const SuCmakeCommand& command = mCommands.at(list.commandIndex);
    if (command.closeParen < 0)
    {
        plan.refusal = QStringLiteral("The command has no closing parenthesis.");
        return plan;
    }

    const auto isBlank = [this](int position)
    {
        return mText.at(position) == QLatin1Char(' ') || mText.at(position) == QLatin1Char('\t');
    };
    const QString commandIndent = indentationOfLine(command.start);

    // Keep a new file in its existing directory block instead of always appending to the end
    // of the whole run. This matters for files that mix several directories in one
    // target_sources() list (build/, common/, workbench/, ...). A directory that has no
    // existing entry keeps the old append-at-end behaviour.
    const QString valueDirectory = pathDirectory(value);
    int groupIndex = -1;
    for (int i = 0; i < list.sources.size(); ++i)
    {
        if (pathDirectory(list.sources.at(i).value) == valueDirectory)
        {
            groupIndex = i;
        }
    }
    if (groupIndex >= 0 && groupIndex + 1 < list.sources.size())
    {
        const SuCmakeArgument& anchorSource = list.sources.at(groupIndex);
        int lineStart = anchorSource.start;
        while (lineStart > 0 && mText.at(lineStart - 1) != QLatin1Char('\n'))
        {
            --lineStart;
        }
        bool ownsLineStart = true;
        for (int i = lineStart; i < anchorSource.start; ++i)
        {
            ownsLineStart = ownsLineStart && isBlank(i);
        }
        if (ownsLineStart)
        {
            int nextArgumentStart = command.closeParen;
            for (const SuCmakeArgument& argument : command.arguments)
            {
                if (argument.start > anchorSource.end && argument.start < nextArgumentStart)
                {
                    nextArgumentStart = argument.start;
                }
            }
            // Insert only when the anchor line ends before the next argument. Inline lists keep
            // the old append-and-reflow layout.
            if (textRange(mText, anchorSource.end, nextArgumentStart).contains(QLatin1Char('\n')))
            {
                int trailingCommentEnd = -1;
                for (const SuCmakeArgument& comment : command.comments)
                {
                    if (comment.start >= anchorSource.end && comment.start < nextArgumentStart &&
                        !textRange(mText, anchorSource.end, comment.start).contains(QLatin1Char('\n')))
                    {
                        trailingCommentEnd = qMax(trailingCommentEnd, comment.end);
                    }
                }
                const int insertPosition = trailingCommentEnd >= 0 ? trailingCommentEnd : anchorSource.end;
                SuTextEdit edit;
                edit.range = rangeFor(insertPosition, 0);
                edit.expected = QString();
                edit.replacement = QLatin1Char('\n') + indentationOfLine(anchorSource.start) +
                                   argumentFor(value);
                plan.edits.append(edit);
                return plan;
            }
        }
    }

    // One argument per line: the indentation of the last listed source when it already owns its
    // line, otherwise four spaces inside the command's own indentation.
    QString argumentIndent = commandIndent + QStringLiteral("    ");
    if (!list.sources.isEmpty())
    {
        const SuCmakeArgument& last = list.sources.last();
        int lineStart = last.start;
        while (lineStart > 0 && mText.at(lineStart - 1) != QLatin1Char('\n'))
        {
            --lineStart;
        }
        bool ownsLineStart = true;
        for (int i = lineStart; i < last.start; ++i)
        {
            ownsLineStart = ownsLineStart && isBlank(i);
        }
        if (ownsLineStart)
        {
            argumentIndent = indentationOfLine(last.start);
        }
    }

    // Is the closing parenthesis already on its own line? When it is not, the new argument gets
    // its own line *and* the parenthesis is moved to its own line as well, so the list stays
    // readable however many files are added.
    int lastTokenEnd = list.anchorEnd;
    for (const SuCmakeArgument& argument : command.arguments)
    {
        if (argument.end > lastTokenEnd && argument.end <= command.closeParen)
        {
            lastTokenEnd = argument.end;
        }
    }
    for (const SuCmakeArgument& comment : command.comments)
    {
        if (comment.end > lastTokenEnd && comment.end <= command.closeParen)
        {
            lastTokenEnd = comment.end;
        }
    }
    const bool closeOnOwnLine = textRange(mText, lastTokenEnd, command.closeParen).contains(QLatin1Char('\n'));

    int commentEnd = -1;
    for (const SuCmakeArgument& comment : command.comments)
    {
        if (comment.start >= list.anchorEnd && comment.start <= list.nextStart)
        {
            commentEnd = qMax(commentEnd, comment.end);
        }
    }

    int insertPosition = command.closeParen;
    QString insertion;
    if (commentEnd >= 0)
    {
        // A trailing comment keeps its line: the new argument starts after it.
        insertPosition = commentEnd;
        insertion = QLatin1Char('\n') + argumentIndent + argumentFor(value);
        if (!closeOnOwnLine)
        {
            insertion += QLatin1Char('\n') + commandIndent;
        }
    }
    else if (closeOnOwnLine)
    {
        insertPosition = list.anchorEnd;
        insertion = QLatin1Char('\n') + argumentIndent + argumentFor(value);
    }
    else
    {
        insertion = QLatin1Char('\n') + argumentIndent + argumentFor(value) + QLatin1Char('\n') + commandIndent;
    }

    SuTextEdit edit;
    edit.range = rangeFor(insertPosition, 0);
    edit.expected = QString();
    edit.replacement = insertion;
    plan.edits.append(edit);
    return plan;
}

SuCmakeEditPlan SuCmakeFileModel::planRemove(const SuCmakeSourceList& list, const QString& value) const
{
    SuCmakeEditPlan plan;
    if (hasErrors())
    {
        plan.refusal = QStringLiteral("The file has a syntax error; it was not modified.");
        return plan;
    }

    const auto isBlank = [this](int position)
    {
        return mText.at(position) == QLatin1Char(' ') || mText.at(position) == QLatin1Char('\t');
    };

    for (const SuCmakeArgument& source : list.sources)
    {
        if (!samePath(source.value, value))
        {
            continue;
        }

        int lineStart = source.start;
        while (lineStart > 0 && mText.at(lineStart - 1) != QLatin1Char('\n'))
        {
            --lineStart;
        }
        int lineEnd = source.end;
        while (lineEnd < mText.size() && mText.at(lineEnd) != QLatin1Char('\n'))
        {
            ++lineEnd;
        }
        bool blankBefore = true;
        for (int i = lineStart; i < source.start; ++i)
        {
            blankBefore = blankBefore && isBlank(i);
        }
        bool blankAfter = true;
        for (int i = source.end; i < lineEnd; ++i)
        {
            blankAfter = blankAfter && isBlank(i);
        }

        int start = source.start;
        int end = source.end;
        if (blankBefore && blankAfter)
        {
            // The argument owns its line: drop the line and its break, so no blank line remains.
            start = lineStart;
            if (start > 0 && mText.at(start - 1) == QLatin1Char('\n'))
            {
                --start;
            }
            else if (lineEnd < mText.size() && mText.at(lineEnd) == QLatin1Char('\n'))
            {
                // The very first line (no preceding break): drop the following one instead.
                end = lineEnd + 1;
            }
        }
        else
        {
            // Inline: remove the argument and exactly one separator run. Removing both sides
            // would glue the neighbours together (a.cpp b.cpp c.cpp -> a.cppc.cpp).
            int trailing = end;
            while (trailing < mText.size() && isBlank(trailing))
            {
                ++trailing;
            }
            if (trailing > end)
            {
                end = trailing;
            }
            else
            {
                while (start > 0 && isBlank(start - 1))
                {
                    --start;
                }
            }
        }

        SuTextEdit edit;
        edit.range = rangeFor(start, end - start);
        edit.expected = mText.mid(start, end - start);
        edit.replacement = QString();
        plan.edits.append(edit);
    }
    return plan;
}

SuCmakeEditPlan
SuCmakeFileModel::planReplace(const SuCmakeSourceList& list, const QString& oldValue, const QString& newValue) const
{
    SuCmakeEditPlan plan;
    if (hasErrors())
    {
        plan.refusal = QStringLiteral("The file has a syntax error; it was not modified.");
        return plan;
    }
    if (samePath(oldValue, newValue))
    {
        return plan;
    }
    return planReplaceArguments(list.sources, oldValue, newValue);
}

SuCmakeEditPlan SuCmakeFileModel::planReplaceArguments(const QList<SuCmakeArgument>& arguments,
                                                       const QString& oldValue,
                                                       const QString& newValue) const
{
    SuCmakeEditPlan plan;
    if (hasErrors())
    {
        plan.refusal = QStringLiteral("The file has a syntax error; it was not modified.");
        return plan;
    }
    if (samePath(oldValue, newValue))
    {
        return plan;
    }
    const QString replacement = argumentFor(newValue);
    for (const SuCmakeArgument& argument : arguments)
    {
        if (!samePath(argument.value, oldValue))
        {
            continue;
        }
        SuTextEdit edit;
        edit.range = rangeFor(argument.start, argument.end - argument.start);
        edit.expected = argument.text;
        edit.replacement = replacement;
        plan.edits.append(edit);
    }
    return plan;
}

SuCmakeEditPlan SuCmakeFileModel::planRenameSubdirectory(const SuCmakeCommand& command, const QString& newValue) const
{
    SuCmakeEditPlan plan;
    if (hasErrors())
    {
        plan.refusal = QStringLiteral("The file has a syntax error; it was not modified.");
        return plan;
    }
    if (command.arguments.isEmpty())
    {
        plan.refusal = QStringLiteral("The command has no directory argument.");
        return plan;
    }
    const SuCmakeArgument& directory = command.arguments.first();
    SuTextEdit edit;
    edit.range = rangeFor(directory.start, directory.end - directory.start);
    edit.expected = directory.text;
    edit.replacement = argumentFor(newValue);
    plan.edits.append(edit);
    return plan;
}

QT_END_NAMESPACE
