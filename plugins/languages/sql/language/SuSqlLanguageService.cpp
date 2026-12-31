// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlLanguageService.h"

#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuSyntaxTree.h"
#include "SuTextEncoding.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <tree_sitter/api.h>

#include <algorithm>
#include <cstring>
#include <functional>

extern "C" const TSLanguage* tree_sitter_sql(void);

QT_BEGIN_NAMESPACE

namespace
{

const QStringList& sqlKeywords()
{
    static const QStringList keywords {
        QStringLiteral("ADD"),
        QStringLiteral("ALL"),
        QStringLiteral("ALTER"),
        QStringLiteral("AND"),
        QStringLiteral("ANY"),
        QStringLiteral("AS"),
        QStringLiteral("ASC"),
        QStringLiteral("BEGIN"),
        QStringLiteral("BETWEEN"),
        QStringLiteral("BY"),
        QStringLiteral("CASCADE"),
        QStringLiteral("CASE"),
        QStringLiteral("CAST"),
        QStringLiteral("CHECK"),
        QStringLiteral("COLLATE"),
        QStringLiteral("COLUMN"),
        QStringLiteral("COMMIT"),
        QStringLiteral("CONFLICT"),
        QStringLiteral("CONSTRAINT"),
        QStringLiteral("CREATE"),
        QStringLiteral("CROSS"),
        QStringLiteral("CURRENT"),
        QStringLiteral("CURRENT_DATE"),
        QStringLiteral("CURRENT_TIME"),
        QStringLiteral("CURRENT_TIMESTAMP"),
        QStringLiteral("DATABASE"),
        QStringLiteral("DEFAULT"),
        QStringLiteral("DELETE"),
        QStringLiteral("DESC"),
        QStringLiteral("DISTINCT"),
        QStringLiteral("DO"),
        QStringLiteral("DROP"),
        QStringLiteral("ELSE"),
        QStringLiteral("END"),
        QStringLiteral("EXCEPT"),
        QStringLiteral("EXISTS"),
        QStringLiteral("EXPLAIN"),
        QStringLiteral("FALSE"),
        QStringLiteral("FETCH"),
        QStringLiteral("FILTER"),
        QStringLiteral("FOREIGN"),
        QStringLiteral("FROM"),
        QStringLiteral("FULL"),
        QStringLiteral("FUNCTION"),
        QStringLiteral("GENERATED"),
        QStringLiteral("GRANT"),
        QStringLiteral("GROUP"),
        QStringLiteral("HAVING"),
        QStringLiteral("IF"),
        QStringLiteral("IN"),
        QStringLiteral("INDEX"),
        QStringLiteral("INNER"),
        QStringLiteral("INSERT"),
        QStringLiteral("INTERSECT"),
        QStringLiteral("INTO"),
        QStringLiteral("IS"),
        QStringLiteral("JOIN"),
        QStringLiteral("KEY"),
        QStringLiteral("LANGUAGE"),
        QStringLiteral("LATERAL"),
        QStringLiteral("LEFT"),
        QStringLiteral("LIKE"),
        QStringLiteral("LIMIT"),
        QStringLiteral("MATERIALIZED"),
        QStringLiteral("NATURAL"),
        QStringLiteral("NOT"),
        QStringLiteral("NOTHING"),
        QStringLiteral("NULL"),
        QStringLiteral("NULLS"),
        QStringLiteral("OFFSET"),
        QStringLiteral("ON"),
        QStringLiteral("ONLY"),
        QStringLiteral("OR"),
        QStringLiteral("ORDER"),
        QStringLiteral("OUTER"),
        QStringLiteral("OVER"),
        QStringLiteral("PARTITION"),
        QStringLiteral("PRIMARY"),
        QStringLiteral("PROCEDURE"),
        QStringLiteral("RECURSIVE"),
        QStringLiteral("REFERENCES"),
        QStringLiteral("REFRESH"),
        QStringLiteral("RENAME"),
        QStringLiteral("REPLACE"),
        QStringLiteral("RESTRICT"),
        QStringLiteral("RETURNING"),
        QStringLiteral("RETURNS"),
        QStringLiteral("REVOKE"),
        QStringLiteral("RIGHT"),
        QStringLiteral("ROLLBACK"),
        QStringLiteral("ROW"),
        QStringLiteral("ROWS"),
        QStringLiteral("SCHEMA"),
        QStringLiteral("SELECT"),
        QStringLiteral("SEQUENCE"),
        QStringLiteral("SET"),
        QStringLiteral("TABLE"),
        QStringLiteral("TEMP"),
        QStringLiteral("TEMPORARY"),
        QStringLiteral("THEN"),
        QStringLiteral("TO"),
        QStringLiteral("TRANSACTION"),
        QStringLiteral("TRIGGER"),
        QStringLiteral("TRUE"),
        QStringLiteral("TRUNCATE"),
        QStringLiteral("UNION"),
        QStringLiteral("UNIQUE"),
        QStringLiteral("UPDATE"),
        QStringLiteral("USING"),
        QStringLiteral("VACUUM"),
        QStringLiteral("VALUES"),
        QStringLiteral("VIEW"),
        QStringLiteral("WHEN"),
        QStringLiteral("WHERE"),
        QStringLiteral("WHILE"),
        QStringLiteral("WITH"),
        QStringLiteral("WITHOUT"),
        QStringLiteral("ZONE"),
        QStringLiteral("BOOLEAN"),
        QStringLiteral("INT"),
        QStringLiteral("INTEGER"),
        QStringLiteral("BIGINT"),
        QStringLiteral("SMALLINT"),
        QStringLiteral("TINYINT"),
        QStringLiteral("DECIMAL"),
        QStringLiteral("NUMERIC"),
        QStringLiteral("REAL"),
        QStringLiteral("DOUBLE"),
        QStringLiteral("FLOAT"),
        QStringLiteral("CHAR"),
        QStringLiteral("VARCHAR"),
        QStringLiteral("TEXT"),
        QStringLiteral("DATE"),
        QStringLiteral("TIME"),
        QStringLiteral("TIMESTAMP"),
        QStringLiteral("TIMESTAMPTZ"),
        QStringLiteral("INTERVAL"),
        QStringLiteral("BLOB"),
        QStringLiteral("BYTEA"),
        QStringLiteral("JSON"),
        QStringLiteral("JSONB"),
        QStringLiteral("UUID"),
        QStringLiteral("SERIAL"),
        QStringLiteral("BIGSERIAL"),
    };
    return keywords;
}

const QStringList& sqlFunctions()
{
    static const QStringList functions {
        QStringLiteral("ABS"),          QStringLiteral("AVG"),
        QStringLiteral("CAST"),         QStringLiteral("CEIL"),
        QStringLiteral("COALESCE"),     QStringLiteral("CONCAT"),
        QStringLiteral("COUNT"),        QStringLiteral("CURRENT_DATE"),
        QStringLiteral("CURRENT_TIME"), QStringLiteral("CURRENT_TIMESTAMP"),
        QStringLiteral("DENSE_RANK"),   QStringLiteral("FLOOR"),
        QStringLiteral("GREATEST"),     QStringLiteral("JSON_AGG"),
        QStringLiteral("JSONB_AGG"),    QStringLiteral("LAG"),
        QStringLiteral("LEAD"),         QStringLiteral("LEAST"),
        QStringLiteral("LENGTH"),       QStringLiteral("LOWER"),
        QStringLiteral("LTRIM"),        QStringLiteral("MAX"),
        QStringLiteral("MIN"),          QStringLiteral("NOW"),
        QStringLiteral("NULLIF"),       QStringLiteral("RANK"),
        QStringLiteral("ROUND"),        QStringLiteral("ROW_NUMBER"),
        QStringLiteral("RTRIM"),        QStringLiteral("SUBSTRING"),
        QStringLiteral("SUM"),          QStringLiteral("TRIM"),
        QStringLiteral("UPPER"),
    };
    return functions;
}

QString normalizedPath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

QList<int> lineStartsOf(const QString& text)
{
    QList<int> starts { 0 };
    for (int index = 0; index < text.size(); ++index)
    {
        if (text.at(index) == QLatin1Char { '\n' })
        {
            starts.append(index + 1);
        }
    }
    return starts;
}

SuTextPosition positionAtOffset(const QList<int>& lineStarts, int offset)
{
    if (lineStarts.isEmpty())
    {
        return {};
    }
    const auto it = std::upper_bound(lineStarts.cbegin(), lineStarts.cend(), offset);
    const int line = qMax(0, static_cast<int>(it - lineStarts.cbegin()) - 1);
    return { line, offset - lineStarts.at(line) };
}

int offsetAtPosition(const QList<int>& lineStarts, const QString& text, const SuTextPosition& position)
{
    if (lineStarts.isEmpty() || position.line < 0 || position.line >= lineStarts.size())
    {
        return -1;
    }
    const int lineStart = lineStarts.at(position.line);
    const int lineEnd = position.line + 1 < lineStarts.size() ? lineStarts.at(position.line + 1) - 1 : text.size();
    return qBound(lineStart, lineStart + qMax(0, position.character), qMax(lineStart, lineEnd));
}

SuRange rangeForOffsets(const QList<int>& lineStarts, int start, int end)
{
    return { positionAtOffset(lineStarts, start), positionAtOffset(lineStarts, end) };
}

bool isIdentifierChar(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char { '_' } || character == QLatin1Char { '$' };
}

struct TokenRange
{
    int start { 0 };
    int end { 0 };
};

TokenRange tokenAt(const QString& text, int offset)
{
    const int bounded = qBound(0, offset, text.size());
    int start = bounded;
    while (start > 0 && isIdentifierChar(text.at(start - 1)))
    {
        --start;
    }
    int end = bounded;
    while (end < text.size() && isIdentifierChar(text.at(end)))
    {
        ++end;
    }
    return { start, end };
}

QList<QString> dottedPartsBefore(const QString& text, int limit)
{
    QList<QString> parts;
    int position = qBound(0, limit, text.size());
    while (position > 0)
    {
        int cursor = position;
        while (cursor > 0 && text.at(cursor - 1).isSpace())
        {
            --cursor;
        }
        // A qualifier exists only when a dot separates it from the token we already have.
        if (cursor == 0 || text.at(cursor - 1) != QLatin1Char { '.' })
        {
            break;
        }
        --cursor;
        while (cursor > 0 && text.at(cursor - 1).isSpace())
        {
            --cursor;
        }
        int start = cursor;
        while (start > 0 && isIdentifierChar(text.at(start - 1)))
        {
            --start;
        }
        if (start == cursor)
        {
            break;
        }
        parts.prepend(text.mid(start, cursor - start));
        position = start;
    }
    return parts;
}

QString unquoteIdentifier(QString identifier)
{
    identifier = identifier.trimmed();
    if (identifier.size() >= 2)
    {
        const QChar first = identifier.at(0);
        const QChar last = identifier.at(identifier.size() - 1);
        if ((first == QLatin1Char { '"' } && last == QLatin1Char { '"' }) ||
            (first == QLatin1Char { '`' } && last == QLatin1Char { '`' }) ||
            (first == QLatin1Char { '[' } && last == QLatin1Char { ']' }))
        {
            identifier = identifier.mid(1, identifier.size() - 2);
            identifier.replace(QStringLiteral("\"\""), QStringLiteral("\""));
        }
    }
    return identifier;
}

QString nodeType(TSNode node)
{
    return QString::fromUtf8(ts_node_type(node));
}

TSNode directNamedChild(TSNode node, const char* type)
{
    const uint32_t count = ts_node_named_child_count(node);
    for (uint32_t index = 0; index < count; ++index)
    {
        const TSNode child = ts_node_named_child(node, index);
        if (std::strcmp(ts_node_type(child), type) == 0)
        {
            return child;
        }
    }
    return {};
}

QString nodeText(const SuSyntaxTree& tree, const QString& text, TSNode node)
{
    const int start = tree.utf16PositionFromByte(ts_node_start_byte(node));
    const int end = tree.utf16PositionFromByte(ts_node_end_byte(node));
    if (start < 0 || end < start)
    {
        return {};
    }
    return text.mid(start, end - start);
}

SuRange nodeRange(const SuSyntaxTree& tree, const QList<int>& lineStarts, TSNode node)
{
    const int start = tree.utf16PositionFromByte(ts_node_start_byte(node));
    const int end = tree.utf16PositionFromByte(ts_node_end_byte(node));
    return rangeForOffsets(lineStarts, start, end);
}

QString kindNameForType(const QString& type)
{
    QString name = type;
    if (name.startsWith(QLatin1String { "create_" }))
    {
        name = name.mid(7);
    }
    name.replace(QLatin1Char { '_' }, QLatin1Char { ' ' });
    return name.toUpper();
}

SuSqlObjectInfo::Kind kindForType(const QString& type)
{
    if (type == QLatin1String { "create_table" })
    {
        return SuSqlObjectInfo::Kind::Table;
    }
    if (type == QLatin1String { "create_view" } || type == QLatin1String { "create_materialized_view" })
    {
        return SuSqlObjectInfo::Kind::View;
    }
    if (type == QLatin1String { "create_index" })
    {
        return SuSqlObjectInfo::Kind::Index;
    }
    if (type == QLatin1String { "create_function" })
    {
        return SuSqlObjectInfo::Kind::Function;
    }
    if (type == QLatin1String { "create_procedure" })
    {
        return SuSqlObjectInfo::Kind::Procedure;
    }
    if (type == QLatin1String { "create_trigger" })
    {
        return SuSqlObjectInfo::Kind::Trigger;
    }
    return SuSqlObjectInfo::Kind::Other;
}

int documentSymbolKind(SuSqlObjectInfo::Kind kind)
{
    switch (kind)
    {
    case SuSqlObjectInfo::Kind::Table:
        return 5; // Class
    case SuSqlObjectInfo::Kind::View:
        return 11; // Interface
    case SuSqlObjectInfo::Kind::Index:
        return 7; // Property
    case SuSqlObjectInfo::Kind::Function:
    case SuSqlObjectInfo::Kind::Procedure:
    case SuSqlObjectInfo::Kind::Trigger:
        return 12; // Function
    case SuSqlObjectInfo::Kind::Other:
        return 13; // Variable-ish generic symbol
    }
    return 13;
}

QStringList tableReferenceParts(const QString& reference)
{
    return reference.split(QLatin1Char { '.' }, Qt::SkipEmptyParts);
}

QList<int> objectIndexesForReference(const QList<SuSqlObjectInfo>& objects, const QString& reference)
{
    const QStringList parts = tableReferenceParts(reference);
    if (parts.isEmpty())
    {
        return {};
    }
    const QString name = parts.last().toLower();
    const QString schema = parts.size() >= 2 ? parts.at(parts.size() - 2).toLower() : QString();
    QList<int> indexes;
    for (int index = 0; index < objects.size(); ++index)
    {
        const SuSqlObjectInfo& object = objects.at(index);
        if (object.name.toLower() != name)
        {
            continue;
        }
        if (!schema.isEmpty() && object.schema.toLower() != schema)
        {
            continue;
        }
        indexes.append(index);
    }
    return indexes;
}

} // namespace

SuSqlLanguageService::SuSqlLanguageService(QObject* parent) :
    SuLanguageService { parent }
{
}

QString SuSqlLanguageService::serviceName() const
{
    return QStringLiteral("sql");
}

bool SuSqlLanguageService::isAvailable() const
{
    return true;
}

QString SuSqlLanguageService::statusText() const
{
    return {};
}

void SuSqlLanguageService::markIndexDirty()
{
    mIndexDirty = true;
}

void SuSqlLanguageService::ensureDocumentOpen(const QString& path, const QString& text, int version)
{
    Q_UNUSED(version)
    const QString normalized = normalizedPath(path);
    if (normalized.isEmpty())
    {
        return;
    }
    if (!mOpenDocs.contains(normalized) || mOpenDocs.value(normalized) != text)
    {
        mOpenDocs.insert(normalized, text);
        markIndexDirty();
    }
}

void SuSqlLanguageService::didChange(const QString& path, const QString& text, int version)
{
    ensureDocumentOpen(path, text, version);
}

void SuSqlLanguageService::didSave(const QString& path)
{
    if (QFileInfo { path }.suffix().compare(QStringLiteral("sql"), Qt::CaseInsensitive) == 0)
    {
        markIndexDirty();
    }
}

void SuSqlLanguageService::didClose(const QString& path)
{
    const QString normalized = normalizedPath(path);
    if (mOpenDocs.remove(normalized))
    {
        markIndexDirty();
    }
}

void SuSqlLanguageService::filesChangedOnDisk(const QStringList& paths)
{
    for (const QString& path : paths)
    {
        if (QFileInfo { path }.suffix().compare(QStringLiteral("sql"), Qt::CaseInsensitive) == 0)
        {
            markIndexDirty();
            return;
        }
    }
}

QString SuSqlLanguageService::documentText(const QString& path) const
{
    const QString normalized = normalizedPath(path);
    if (mOpenDocs.contains(normalized))
    {
        return mOpenDocs.value(normalized);
    }
    QFile file { normalized };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    const SuTextEncoding::Decoded decoded =
        SuTextEncoding::decode(file.readAll(), SuTextEncoding::defaultForPath(normalized), false);
    return decoded.ok ? decoded.text : QString {};
}

QString SuSqlLanguageService::indexRootFor(const QString& path) const
{
    const QString normalized = normalizedPath(path);
    if (auto* manager = SuProjectManager::instance(); manager && manager->isInitialized())
    {
        if (SuProject* project = manager->containingProject(normalized))
        {
            return QDir::cleanPath(project->location());
        }
    }
    return QFileInfo { normalized }.absolutePath();
}

QStringList SuSqlLanguageService::sqlFilesUnder(const QString& root) const
{
    QStringList files;
    if (root.isEmpty())
    {
        return files;
    }
    const QFileInfo rootInfo { root };
    if (!rootInfo.isDir())
    {
        if (rootInfo.isFile() && rootInfo.suffix().compare(QStringLiteral("sql"), Qt::CaseInsensitive) == 0)
        {
            files.append(QDir::cleanPath(rootInfo.absoluteFilePath()));
        }
        return files;
    }

    std::function<void(const QString&, int)> visit = [&](const QString& directory, int depth)
    {
        if (files.size() >= 2000 || depth > 24)
        {
            return;
        }
        const QFileInfoList entries = QDir { directory }.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
        for (const QFileInfo& entry : entries)
        {
            if (entry.isDir())
            {
                const QString name = entry.fileName();
                if (name.startsWith(QLatin1Char { '.' }) || name == QLatin1String { "build" } ||
                    name.startsWith(QLatin1String { "cmake-build-" }) || name == QLatin1String { "node_modules" } ||
                    name == QLatin1String { "target" } || name == QLatin1String { "out" } || entry.isSymLink())
                {
                    continue;
                }
                visit(entry.absoluteFilePath(), depth + 1);
            }
            else if (entry.suffix().compare(QStringLiteral("sql"), Qt::CaseInsensitive) == 0)
            {
                files.append(QDir::cleanPath(entry.absoluteFilePath()));
                if (files.size() >= 2000)
                {
                    return;
                }
            }
        }
    };
    visit(root, 0);
    return files;
}

QList<SuSqlObjectInfo> SuSqlLanguageService::parseFile(const QString& path, const QString& text) const
{
    QList<SuSqlObjectInfo> objects;
    if (text.isEmpty())
    {
        return objects;
    }

    SuSyntaxTree tree { tree_sitter_sql() };
    if (!tree.reset(text) || !tree.tree())
    {
        return objects;
    }

    const QList<int> lineStarts = lineStartsOf(text);
    const TSNode root = ts_tree_root_node(tree.tree());
    const uint32_t statementCount = ts_node_named_child_count(root);
    for (uint32_t statementIndex = 0; statementIndex < statementCount; ++statementIndex)
    {
        const TSNode statement = ts_node_named_child(root, statementIndex);
        const uint32_t childCount = ts_node_named_child_count(statement);
        for (uint32_t childIndex = 0; childIndex < childCount; ++childIndex)
        {
            const TSNode node = ts_node_named_child(statement, childIndex);
            const QString type = nodeType(node);
            if (!type.startsWith(QLatin1String { "create_" }))
            {
                continue;
            }

            SuSqlObjectInfo object;
            object.path = path;
            object.kind = kindForType(type);
            object.kindName = kindNameForType(type);

            TSNode nameNode {};
            if (type == QLatin1String { "create_index" })
            {
                nameNode = ts_node_child_by_field_name(node, "column", 6);
                if (ts_node_is_null(nameNode))
                {
                    nameNode = directNamedChild(node, "identifier");
                }
            }
            else
            {
                const TSNode reference = directNamedChild(node, "object_reference");
                if (!ts_node_is_null(reference))
                {
                    nameNode = ts_node_child_by_field_name(reference, "name", 4);
                    const TSNode schemaNode = ts_node_child_by_field_name(reference, "schema", 6);
                    if (!ts_node_is_null(schemaNode))
                    {
                        object.schema = unquoteIdentifier(nodeText(tree, text, schemaNode));
                    }
                }
            }
            if (ts_node_is_null(nameNode))
            {
                continue;
            }

            object.name = unquoteIdentifier(nodeText(tree, text, nameNode));
            if (object.name.isEmpty())
            {
                continue;
            }
            object.nameRange = nodeRange(tree, lineStarts, nameNode);
            object.range = nodeRange(tree, lineStarts, node);

            if (type == QLatin1String { "create_table" })
            {
                const TSNode definitions = directNamedChild(node, "column_definitions");
                if (!ts_node_is_null(definitions))
                {
                    const uint32_t definitionCount = ts_node_named_child_count(definitions);
                    for (uint32_t definitionIndex = 0; definitionIndex < definitionCount; ++definitionIndex)
                    {
                        const TSNode column = ts_node_named_child(definitions, definitionIndex);
                        if (nodeType(column) != QLatin1String { "column_definition" })
                        {
                            continue;
                        }
                        const TSNode columnName = ts_node_child_by_field_name(column, "name", 4);
                        if (ts_node_is_null(columnName))
                        {
                            continue;
                        }

                        SuSqlColumnInfo info;
                        info.path = path;
                        info.name = unquoteIdentifier(nodeText(tree, text, columnName));
                        if (info.name.isEmpty())
                        {
                            continue;
                        }
                        info.nameRange = nodeRange(tree, lineStarts, columnName);
                        info.range = nodeRange(tree, lineStarts, column);
                        info.definition = nodeText(tree, text, column).simplified();

                        QStringList typeParts;
                        const uint32_t columnChildCount = ts_node_child_count(column);
                        for (uint32_t columnChildIndex = 0; columnChildIndex < columnChildCount; ++columnChildIndex)
                        {
                            const char* fieldName = ts_node_field_name_for_child(column, columnChildIndex);
                            if (fieldName && std::strcmp(fieldName, "type") == 0)
                            {
                                typeParts.append(nodeText(tree, text, ts_node_child(column, columnChildIndex)));
                            }
                        }
                        info.type = typeParts.join(QLatin1Char { ' ' }).simplified();
                        object.columns.append(info);
                    }
                }
            }
            objects.append(object);
        }
    }
    return objects;
}

void SuSqlLanguageService::ensureIndex(const QString& path)
{
    const QString root = indexRootFor(path);
    if (!mIndexDirty && root == mIndexRoot)
    {
        return;
    }

    mIndexRoot = root;
    mIndexDirty = false;
    mObjects.clear();

    QStringList files = sqlFilesUnder(root);
    for (auto it = mOpenDocs.cbegin(); it != mOpenDocs.cend(); ++it)
    {
        if (!files.contains(it.key()))
        {
            files.append(it.key());
        }
    }

    for (const QString& file : files)
    {
        const QString text = mOpenDocs.contains(file) ? mOpenDocs.value(file) : documentText(file);
        if (text.isEmpty())
        {
            continue;
        }
        mObjects.append(parseFile(file, text));
    }
}

QList<int> SuSqlLanguageService::findObjectIndexes(const QString& name, const QString& schema) const
{
    QList<int> indexes;
    const QString wantedName = name.toLower();
    const QString wantedSchema = schema.toLower();
    for (int index = 0; index < mObjects.size(); ++index)
    {
        const SuSqlObjectInfo& object = mObjects.at(index);
        if (object.name.toLower() != wantedName)
        {
            continue;
        }
        if (!wantedSchema.isEmpty() && object.schema.toLower() != wantedSchema)
        {
            continue;
        }
        indexes.append(index);
    }
    return indexes;
}

int SuSqlLanguageService::findColumnIndex(int objectIndex, const QString& name) const
{
    if (objectIndex < 0 || objectIndex >= mObjects.size())
    {
        return -1;
    }
    const QList<SuSqlColumnInfo>& columns = mObjects.at(objectIndex).columns;
    for (int index = 0; index < columns.size(); ++index)
    {
        if (columns.at(index).name.compare(name, Qt::CaseInsensitive) == 0)
        {
            return index;
        }
    }
    return -1;
}

QString SuSqlLanguageService::statementAround(const QString& text, int offset, int* start, int* end) const
{
    const int length = text.size();
    int previousSeparatorEnd = 0;
    int nextSeparator = length;
    QChar quote;
    bool lineComment = false;
    bool blockComment = false;

    for (int index = 0; index < length; ++index)
    {
        const QChar character = text.at(index);
        if (lineComment)
        {
            if (character == QLatin1Char { '\n' })
            {
                lineComment = false;
            }
            continue;
        }
        if (blockComment)
        {
            if (character == QLatin1Char { '*' } && index + 1 < length && text.at(index + 1) == QLatin1Char { '/' })
            {
                blockComment = false;
                ++index;
            }
            continue;
        }
        if (!quote.isNull())
        {
            if (character == quote)
            {
                if (index + 1 < length && text.at(index + 1) == quote)
                {
                    ++index;
                }
                else
                {
                    quote = QChar();
                }
            }
            else if (character == QLatin1Char { '\\' } && quote == QLatin1Char { '\'' } && index + 1 < length)
            {
                ++index;
            }
            continue;
        }
        if (character == QLatin1Char { '-' } && index + 1 < length && text.at(index + 1) == QLatin1Char { '-' })
        {
            lineComment = true;
            ++index;
            continue;
        }
        if (character == QLatin1Char { '/' } && index + 1 < length && text.at(index + 1) == QLatin1Char { '*' })
        {
            blockComment = true;
            ++index;
            continue;
        }
        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' } || character == QLatin1Char { '`' })
        {
            quote = character;
            continue;
        }
        if (character == QLatin1Char { ';' })
        {
            if (index < offset)
            {
                previousSeparatorEnd = index + 1;
            }
            else if (nextSeparator == length)
            {
                nextSeparator = index;
            }
        }
    }

    int statementStart = previousSeparatorEnd;
    int statementEnd = nextSeparator;
    while (statementStart < length && text.at(statementStart).isSpace())
    {
        ++statementStart;
    }
    while (statementEnd > statementStart && text.at(statementEnd - 1).isSpace())
    {
        --statementEnd;
    }
    if (start)
    {
        *start = statementStart;
    }
    if (end)
    {
        *end = statementEnd;
    }
    return text.mid(statementStart, statementEnd - statementStart);
}

QHash<QString, QString> SuSqlLanguageService::aliasesForStatement(const QString& statement, QStringList* tables) const
{
    static const QSet<QString> clauseWords {
        QStringLiteral("where"),  QStringLiteral("join"),   QStringLiteral("left"),   QStringLiteral("right"),
        QStringLiteral("inner"),  QStringLiteral("outer"),  QStringLiteral("cross"),  QStringLiteral("on"),
        QStringLiteral("group"),  QStringLiteral("order"),  QStringLiteral("having"), QStringLiteral("limit"),
        QStringLiteral("offset"), QStringLiteral("union"),  QStringLiteral("set"),    QStringLiteral("values"),
        QStringLiteral("select"), QStringLiteral("from"),   QStringLiteral("using"),  QStringLiteral("returning"),
        QStringLiteral("and"),    QStringLiteral("or"),     QStringLiteral("not"),    QStringLiteral("as"),
        QStringLiteral("into"),   QStringLiteral("update"), QStringLiteral("delete"),
    };
    const QRegularExpression expression {
        QStringLiteral("\\b(?:from|join|update|into)\\s+"
                       "([A-Za-z_][A-Za-z0-9_$]*(?:\\.[A-Za-z_][A-Za-z0-9_$]*)?)"
                       "(?:\\s+(?:as\\s+)?([A-Za-z_][A-Za-z0-9_$]*))?"),
        QRegularExpression::CaseInsensitiveOption,
    };
    QHash<QString, QString> aliases;
    auto matches = expression.globalMatch(statement);
    while (matches.hasNext())
    {
        const QRegularExpressionMatch match = matches.next();
        const QString table = match.captured(1);
        if (table.isEmpty())
        {
            continue;
        }
        if (tables && !tables->contains(table))
        {
            tables->append(table);
        }
        const QString alias = match.captured(2);
        if (!alias.isEmpty() && !clauseWords.contains(alias.toLower()))
        {
            aliases.insert(alias.toLower(), table);
        }
    }
    return aliases;
}

SuHover SuSqlLanguageService::buildHover(const QString& path, const QString& text, const SuTextPosition& position) const
{
    Q_UNUSED(path)
    SuHover hover;
    if (text.isEmpty())
    {
        return hover;
    }
    const QList<int> lineStarts = lineStartsOf(text);
    const int offset = offsetAtPosition(lineStarts, text, position);
    if (offset < 0)
    {
        return hover;
    }
    const TokenRange token = tokenAt(text, offset);
    if (token.start == token.end)
    {
        return hover;
    }

    const QString word = text.mid(token.start, token.end - token.start);
    const QList<QString> qualifier = dottedPartsBefore(text, token.start);
    QList<QString> parts = qualifier;
    parts.append(word);
    const SuRange range = rangeForOffsets(lineStarts, token.start, token.end);

    const QString statement = statementAround(text, offset, nullptr, nullptr);
    QStringList referencedTables;
    const QHash<QString, QString> aliases = aliasesForStatement(statement, &referencedTables);

    auto objectHoverText = [](const SuSqlObjectInfo& object)
    {
        QStringList lines;
        lines.append(QStringLiteral("**%1** `%2`").arg(object.kindName, object.fullName()));
        lines.append(QString());
        lines.append(QStringLiteral("Defined in `%1:%2`").arg(object.path).arg(object.nameRange.start.line + 1));
        if (!object.columns.isEmpty())
        {
            lines.append(QString());
            lines.append(QStringLiteral("Columns:"));
            const int count = qMin(50, object.columns.size());
            for (int index = 0; index < count; ++index)
            {
                const SuSqlColumnInfo& column = object.columns.at(index);
                lines.append(QStringLiteral("- `%1` %2").arg(column.name, column.type));
            }
            if (object.columns.size() > count)
            {
                lines.append(QStringLiteral("- ..."));
            }
        }
        return lines.join(QLatin1Char { '\n' });
    };

    auto columnHoverText = [](const SuSqlObjectInfo& object, const SuSqlColumnInfo& column)
    {
        QStringList lines;
        lines.append(QStringLiteral("**COLUMN** `%1.%2`").arg(object.fullName(), column.name));
        lines.append(QString());
        if (!column.definition.isEmpty())
        {
            lines.append(QStringLiteral("`%1`").arg(column.definition));
        }
        lines.append(QString());
        lines.append(QStringLiteral("Defined in `%1:%2`").arg(column.path).arg(column.nameRange.start.line + 1));
        return lines.join(QLatin1Char { '\n' });
    };

    // A dotted reference can be either schema.table (an object) or table.column (a column).
    // Try the column first for a two+ part name, because a table usually wins that namespace.
    if (!qualifier.isEmpty())
    {
        QList<int> tableIndexes;
        if (qualifier.size() >= 2)
        {
            tableIndexes = findObjectIndexes(qualifier.last(), qualifier.at(qualifier.size() - 2));
        }
        else
        {
            const QString qualifierName = qualifier.last();
            const auto alias = aliases.constFind(qualifierName.toLower());
            tableIndexes = alias != aliases.cend() ? objectIndexesForReference(mObjects, alias.value()) :
                                                     findObjectIndexes(qualifierName);
        }
        for (int objectIndex : tableIndexes)
        {
            const int columnIndex = findColumnIndex(objectIndex, word);
            if (columnIndex >= 0)
            {
                hover.text =
                    columnHoverText(mObjects.at(objectIndex), mObjects.at(objectIndex).columns.at(columnIndex));
                hover.markdown = true;
                hover.range = range;
                return hover;
            }
        }
    }

    QList<int> objectIndexes;
    if (parts.size() == 1)
    {
        objectIndexes = findObjectIndexes(parts.first());
        if (objectIndexes.isEmpty())
        {
            const auto alias = aliases.constFind(parts.first().toLower());
            if (alias != aliases.cend())
            {
                objectIndexes = objectIndexesForReference(mObjects, alias.value());
            }
        }
    }
    else if (parts.size() == 2)
    {
        objectIndexes = findObjectIndexes(parts.last(), parts.first());
        if (objectIndexes.isEmpty())
        {
            objectIndexes = findObjectIndexes(parts.last());
        }
    }
    else if (parts.size() >= 3)
    {
        objectIndexes = findObjectIndexes(parts.at(parts.size() - 2), parts.at(parts.size() - 3));
    }
    if (!objectIndexes.isEmpty())
    {
        hover.text = objectHoverText(mObjects.at(objectIndexes.first()));
        hover.markdown = true;
        hover.range = range;
        return hover;
    }

    // An unqualified column: prefer the tables named in the current statement, then the project.
    if (parts.size() == 1)
    {
        QList<int> candidateObjects;
        for (const QString& table : referencedTables)
        {
            candidateObjects.append(objectIndexesForReference(mObjects, table));
        }
        if (candidateObjects.isEmpty())
        {
            for (int index = 0; index < mObjects.size(); ++index)
            {
                candidateObjects.append(index);
            }
        }
        for (int objectIndex : candidateObjects)
        {
            const int columnIndex = findColumnIndex(objectIndex, word);
            if (columnIndex >= 0)
            {
                hover.text =
                    columnHoverText(mObjects.at(objectIndex), mObjects.at(objectIndex).columns.at(columnIndex));
                hover.markdown = true;
                hover.range = range;
                return hover;
            }
        }
    }

    return hover;
}

QList<SuLocation>
SuSqlLanguageService::buildDefinition(const QString& path, const QString& text, const SuTextPosition& position) const
{
    Q_UNUSED(path)
    QList<SuLocation> locations;
    if (text.isEmpty())
    {
        return locations;
    }
    const QList<int> lineStarts = lineStartsOf(text);
    const int offset = offsetAtPosition(lineStarts, text, position);
    if (offset < 0)
    {
        return locations;
    }
    const TokenRange token = tokenAt(text, offset);
    if (token.start == token.end)
    {
        return locations;
    }

    const QString word = text.mid(token.start, token.end - token.start);
    const QList<QString> qualifier = dottedPartsBefore(text, token.start);
    QList<QString> parts = qualifier;
    parts.append(word);

    const QString statement = statementAround(text, offset, nullptr, nullptr);
    QStringList referencedTables;
    const QHash<QString, QString> aliases = aliasesForStatement(statement, &referencedTables);

    auto addObjectLocations = [&](const QList<int>& indexes)
    {
        for (int index : indexes)
        {
            locations.append({ mObjects.at(index).path, mObjects.at(index).nameRange });
        }
    };
    auto addColumnLocations = [&](const QList<int>& objectIndexes, const QString& columnName)
    {
        for (int objectIndex : objectIndexes)
        {
            const int columnIndex = findColumnIndex(objectIndex, columnName);
            if (columnIndex >= 0)
            {
                const SuSqlColumnInfo& column = mObjects.at(objectIndex).columns.at(columnIndex);
                locations.append({ column.path, column.nameRange });
            }
        }
    };

    if (!qualifier.isEmpty())
    {
        QList<int> tableIndexes;
        if (qualifier.size() >= 2)
        {
            tableIndexes = findObjectIndexes(qualifier.last(), qualifier.at(qualifier.size() - 2));
        }
        else
        {
            const QString qualifierName = qualifier.last();
            const auto alias = aliases.constFind(qualifierName.toLower());
            tableIndexes = alias != aliases.cend() ? objectIndexesForReference(mObjects, alias.value()) :
                                                     findObjectIndexes(qualifierName);
        }
        addColumnLocations(tableIndexes, word);
        if (!locations.isEmpty())
        {
            return locations;
        }
    }

    QList<int> objectIndexes;
    if (parts.size() == 1)
    {
        objectIndexes = findObjectIndexes(parts.first());
        if (objectIndexes.isEmpty())
        {
            const auto alias = aliases.constFind(parts.first().toLower());
            if (alias != aliases.cend())
            {
                objectIndexes = objectIndexesForReference(mObjects, alias.value());
            }
        }
    }
    else if (parts.size() == 2)
    {
        objectIndexes = findObjectIndexes(parts.last(), parts.first());
        if (objectIndexes.isEmpty())
        {
            objectIndexes = findObjectIndexes(parts.last());
        }
    }
    else if (parts.size() >= 3)
    {
        objectIndexes = findObjectIndexes(parts.at(parts.size() - 2), parts.at(parts.size() - 3));
    }
    if (!objectIndexes.isEmpty())
    {
        addObjectLocations(objectIndexes);
        return locations;
    }

    if (parts.size() == 1)
    {
        QList<int> candidateObjects;
        for (const QString& table : referencedTables)
        {
            candidateObjects.append(objectIndexesForReference(mObjects, table));
        }
        if (candidateObjects.isEmpty())
        {
            for (int index = 0; index < mObjects.size(); ++index)
            {
                candidateObjects.append(index);
            }
        }
        addColumnLocations(candidateObjects, word);
    }
    return locations;
}

QList<SuCompletionItem>
SuSqlLanguageService::buildCompletion(const QString& path, const QString& text, const SuTextPosition& position) const
{
    Q_UNUSED(path)
    QList<SuCompletionItem> items;
    if (text.isEmpty())
    {
        return items;
    }
    const QList<int> lineStarts = lineStartsOf(text);
    const int offset = offsetAtPosition(lineStarts, text, position);
    if (offset < 0)
    {
        return items;
    }

    int wordStart = offset;
    while (wordStart > 0 && isIdentifierChar(text.at(wordStart - 1)))
    {
        --wordStart;
    }
    QList<QString> qualifier;
    int positionBeforeWord = wordStart - 1;
    while (positionBeforeWord >= 0 && text.at(positionBeforeWord).isSpace())
    {
        --positionBeforeWord;
    }
    if (positionBeforeWord >= 0 && text.at(positionBeforeWord) == QLatin1Char { '.' })
    {
        qualifier = dottedPartsBefore(text, wordStart);
    }

    const QString statement = statementAround(text, offset, nullptr, nullptr);
    QStringList referencedTables;
    const QHash<QString, QString> aliases = aliasesForStatement(statement, &referencedTables);

    QSet<QString> seen;
    const auto addItem = [&](const QString& label, const QString& detail, int kind)
    {
        if (label.isEmpty() || items.size() >= 600)
        {
            return;
        }
        const QString key = label.toLower();
        if (seen.contains(key))
        {
            return;
        }
        seen.insert(key);
        SuCompletionItem item;
        item.label = label;
        item.detail = detail;
        item.insertText = label;
        item.filterText = label;
        item.kind = kind;
        items.append(item);
    };

    const auto addObjectColumns = [&](const QList<int>& objectIndexes)
    {
        for (int objectIndex : objectIndexes)
        {
            if (objectIndex < 0 || objectIndex >= mObjects.size())
            {
                continue;
            }
            const SuSqlObjectInfo& object = mObjects.at(objectIndex);
            for (const SuSqlColumnInfo& column : object.columns)
            {
                addItem(column.name, column.type, 5);
            }
        }
    };

    if (!qualifier.isEmpty())
    {
        const QString last = qualifier.last();
        if (qualifier.size() >= 2)
        {
            const QList<int> objects = findObjectIndexes(last, qualifier.at(qualifier.size() - 2));
            addObjectColumns(objects);
        }
        if (items.isEmpty())
        {
            const auto alias = aliases.constFind(last.toLower());
            if (alias != aliases.cend())
            {
                addObjectColumns(objectIndexesForReference(mObjects, alias.value()));
            }
        }
        if (items.isEmpty())
        {
            addObjectColumns(findObjectIndexes(last));
        }
        if (items.isEmpty())
        {
            for (const SuSqlObjectInfo& object : mObjects)
            {
                if (object.schema.compare(last, Qt::CaseInsensitive) == 0 &&
                    (object.kind == SuSqlObjectInfo::Kind::Table || object.kind == SuSqlObjectInfo::Kind::View))
                {
                    addItem(object.name, object.kindName, 7);
                }
            }
        }
        return items;
    }

    for (const QString& keyword : sqlKeywords())
    {
        addItem(keyword, QStringLiteral("keyword"), 14);
    }
    for (const QString& function : sqlFunctions())
    {
        addItem(function, QStringLiteral("function"), 3);
    }
    for (const SuSqlObjectInfo& object : mObjects)
    {
        if (object.kind != SuSqlObjectInfo::Kind::Table && object.kind != SuSqlObjectInfo::Kind::View)
        {
            continue;
        }
        const QString detail =
            object.schema.isEmpty() ? object.kindName : object.schema + QLatin1Char { ' ' } + object.kindName;
        addItem(object.name, detail, 7);
    }
    for (const QString& alias : aliases.keys())
    {
        addItem(alias, QStringLiteral("alias"), 6);
    }

    QList<int> candidateObjects;
    for (const QString& table : referencedTables)
    {
        candidateObjects.append(objectIndexesForReference(mObjects, table));
    }
    if (candidateObjects.isEmpty())
    {
        for (int index = 0; index < mObjects.size(); ++index)
        {
            candidateObjects.append(index);
        }
    }
    addObjectColumns(candidateObjects);
    return items;
}

QList<SuDocumentSymbol> SuSqlLanguageService::buildDocumentSymbols(const QString& path, const QString& text) const
{
    QList<SuDocumentSymbol> symbols;
    const QList<SuSqlObjectInfo> objects = parseFile(path, text);
    for (const SuSqlObjectInfo& object : objects)
    {
        SuDocumentSymbol symbol;
        symbol.name = object.name;
        symbol.detail =
            object.schema.isEmpty() ? object.kindName : object.schema + QLatin1Char { ' ' } + object.kindName;
        symbol.kind = documentSymbolKind(object.kind);
        symbol.range = object.range;
        symbol.selectionRange = object.nameRange;
        for (const SuSqlColumnInfo& column : object.columns)
        {
            SuDocumentSymbol child;
            child.name = column.name;
            child.detail = column.type;
            child.kind = 8; // Field
            child.range = column.range;
            child.selectionRange = column.nameRange;
            symbol.children.append(child);
        }
        symbols.append(symbol);
    }
    return symbols;
}

quint64 SuSqlLanguageService::requestHover(const QString& path, const SuTextPosition& position)
{
    const QString normalized = normalizedPath(path);
    ensureIndex(normalized);
    const SuHover hover = buildHover(normalized, documentText(normalized), position);
    const quint64 token = mNextToken++;
    QTimer::singleShot(0, this, [this, token, hover]()
    {
        emit hoverReady(token, hover);
    });
    return token;
}

quint64 SuSqlLanguageService::requestDefinition(const QString& path, const SuTextPosition& position)
{
    const QString normalized = normalizedPath(path);
    ensureIndex(normalized);
    const QList<SuLocation> locations = buildDefinition(normalized, documentText(normalized), position);
    const quint64 token = mNextToken++;
    QTimer::singleShot(0, this, [this, token, locations]()
    {
        emit definitionReady(token, locations);
    });
    return token;
}

quint64 SuSqlLanguageService::requestDocumentSymbols(const QString& path)
{
    const QString normalized = normalizedPath(path);
    const QList<SuDocumentSymbol> symbols = buildDocumentSymbols(normalized, documentText(normalized));
    const quint64 token = mNextToken++;
    QTimer::singleShot(0, this, [this, token, symbols]()
    {
        emit documentSymbolsReady(token, symbols);
    });
    return token;
}

quint64 SuSqlLanguageService::requestCompletion(const QString& path, const SuTextPosition& position)
{
    const QString normalized = normalizedPath(path);
    ensureIndex(normalized);
    const QList<SuCompletionItem> items = buildCompletion(normalized, documentText(normalized), position);
    const quint64 token = mNextToken++;
    QTimer::singleShot(0, this, [this, token, items]()
    {
        emit completionReady(token, items);
    });
    return token;
}

quint64
SuSqlLanguageService::requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration)
{
    Q_UNUSED(path)
    Q_UNUSED(position)
    Q_UNUSED(includeDeclaration)
    return 0;
}

quint64 SuSqlLanguageService::requestRename(const QString& path, const SuTextPosition& position, const QString& newName)
{
    Q_UNUSED(path)
    Q_UNUSED(position)
    Q_UNUSED(newName)
    return 0;
}

quint64 SuSqlLanguageService::requestFormatting(const QString& path)
{
    Q_UNUSED(path)
    return 0;
}

quint64 SuSqlLanguageService::requestRangeFormatting(const QString& path, const SuRange& range)
{
    Q_UNUSED(path)
    Q_UNUSED(range)
    return 0;
}

quint64 SuSqlLanguageService::requestCodeActions(const QString& path, const SuRange& range)
{
    Q_UNUSED(path)
    Q_UNUSED(range)
    return 0;
}

QT_END_NAMESPACE
