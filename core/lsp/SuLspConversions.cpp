// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspConversions.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonValue>
#include <QTextBlock>
#include <QTextDocument>
#include <QUrl>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int MaximumHoverBytes { 64 * 1024 };
constexpr int MaximumCompletionItems { 500 };
constexpr int MaximumSymbolDepth { 64 };

SuTextPosition positionFromValue(const QJsonObject& object)
{
    SuTextPosition position;
    position.line = qMax(0, object.value(QStringLiteral("line")).toInt());
    position.character = qMax(0, object.value(QStringLiteral("character")).toInt());
    return position;
}

SuDiagnosticSeverity severityFromValue(int severity)
{
    if (severity >= static_cast<int>(SuDiagnosticSeverity::Error) &&
        severity <= static_cast<int>(SuDiagnosticSeverity::Hint))
    {
        return static_cast<SuDiagnosticSeverity>(severity);
    }

    return SuDiagnosticSeverity::Information;
}

SuLocation locationFromObject(const QJsonObject& object)
{
    SuLocation location;
    QJsonObject rangeObject;

    if (object.contains(QStringLiteral("targetUri")))
    {
        location.path = SuLspConversions::uriToPath(object.value(QStringLiteral("targetUri")).toString());
        rangeObject = object.value(QStringLiteral("targetSelectionRange")).toObject();
        if (rangeObject.isEmpty())
        {
            rangeObject = object.value(QStringLiteral("targetRange")).toObject();
        }
    }
    else
    {
        location.path = SuLspConversions::uriToPath(object.value(QStringLiteral("uri")).toString());
        rangeObject = object.value(QStringLiteral("range")).toObject();
    }

    location.range = SuLspConversions::rangeFromJson(rangeObject);
    return location;
}

void appendHoverPart(const QJsonValue& value, QStringList* parts, bool* markdown)
{
    if (value.isString())
    {
        parts->append(value.toString());
        return;
    }

    if (value.isArray())
    {
        for (const QJsonValue& part : value.toArray())
        {
            appendHoverPart(part, parts, markdown);
        }
        return;
    }

    if (!value.isObject())
    {
        return;
    }

    const QJsonObject object = value.toObject();
    const QString text = object.value(QStringLiteral("value")).toString();
    if (object.value(QStringLiteral("kind")).toString() == QStringLiteral("markdown"))
    {
        *markdown = true;
    }

    if (!text.isEmpty())
    {
        parts->append(text);
    }
}

bool symbolFromObject(const QJsonObject& object, int depth, SuDocumentSymbol* symbol)
{
    if (!symbol || depth > MaximumSymbolDepth)
    {
        return false;
    }

    symbol->name = object.value(QStringLiteral("name")).toString();
    symbol->detail = object.value(QStringLiteral("detail")).toString();
    symbol->kind = object.value(QStringLiteral("kind")).toInt();

    const bool hierarchical =
        object.contains(QStringLiteral("selectionRange")) || object.contains(QStringLiteral("children"));

    if (hierarchical)
    {
        symbol->range = SuLspConversions::rangeFromJson(object.value(QStringLiteral("range")).toObject());
        symbol->selectionRange =
            SuLspConversions::rangeFromJson(object.value(QStringLiteral("selectionRange")).toObject());
        if (symbol->selectionRange.start.line == 0 && symbol->selectionRange.end.line == 0 &&
            symbol->selectionRange.end.character == 0 && object.value(QStringLiteral("selectionRange")).isUndefined())
        {
            symbol->selectionRange = symbol->range;
        }

        const QJsonArray children = object.value(QStringLiteral("children")).toArray();
        for (const QJsonValue& childValue : children)
        {
            if (!childValue.isObject())
            {
                continue;
            }

            SuDocumentSymbol child;
            if (symbolFromObject(childValue.toObject(), depth + 1, &child))
            {
                symbol->children.append(child);
            }
        }
    }
    else
    {
        // Flat SymbolInformation carries its range under location.range.
        const QJsonObject location = object.value(QStringLiteral("location")).toObject();
        symbol->range = SuLspConversions::rangeFromJson(location.value(QStringLiteral("range")).toObject());
        symbol->selectionRange = symbol->range;
    }

    return !symbol->name.isEmpty() || !symbol->children.isEmpty();
}

/// Expands the LSP snippet syntax the editor supports into plain text. Only tab stops and
/// placeholders with a default are meaningful here (the completion list is a real widget, not
/// an inline snippet engine): `${1:default}` becomes `default`, `$1`/`${1}` disappear, and `$0`
/// records the caret position. Choices and variables are not produced by the servers gusu uses.
QString expandCompletionSnippet(const QString& snippet, int* cursorOffset)
{
    QString text;
    int index = 0;
    while (index < snippet.size())
    {
        const QChar current = snippet.at(index);
        if (current == QLatin1Char { '\\' } && index + 1 < snippet.size())
        {
            text.append(snippet.at(index + 1));
            index += 2;
            continue;
        }

        if (current != QLatin1Char { '$' })
        {
            text.append(current);
            ++index;
            continue;
        }

        if (index + 1 >= snippet.size())
        {
            text.append(current);
            ++index;
            continue;
        }

        if (snippet.at(index + 1).isDigit())
        {
            int number = 0;
            int next = index + 1;
            while (next < snippet.size() && snippet.at(next).isDigit())
            {
                number = number * 10 + snippet.at(next).digitValue();
                ++next;
            }
            if (number == 0 && cursorOffset)
            {
                *cursorOffset = text.size();
            }
            index = next;
            continue;
        }

        if (snippet.at(index + 1) != QLatin1Char { '{' })
        {
            text.append(current);
            ++index;
            continue;
        }

        int next = index + 2;
        int number = 0;
        bool hasNumber = false;
        while (next < snippet.size() && snippet.at(next).isDigit())
        {
            number = number * 10 + snippet.at(next).digitValue();
            hasNumber = true;
            ++next;
        }

        if (!hasNumber || next >= snippet.size())
        {
            text.append(current);
            ++index;
            continue;
        }

        if (snippet.at(next) == QLatin1Char { '}' })
        {
            if (number == 0 && cursorOffset)
            {
                *cursorOffset = text.size();
            }
            index = next + 1;
            continue;
        }

        if (snippet.at(next) != QLatin1Char { ':' })
        {
            text.append(current);
            ++index;
            continue;
        }

        int depth = 1;
        ++next;
        int defaultStart = next;
        while (next < snippet.size() && depth > 0)
        {
            if (snippet.at(next) == QLatin1Char { '{' })
            {
                ++depth;
            }
            else if (snippet.at(next) == QLatin1Char { '}' })
            {
                --depth;
            }
            ++next;
        }
        if (depth != 0)
        {
            text.append(current);
            ++index;
            continue;
        }

        text.append(snippet.mid(defaultStart, next - defaultStart - 1));
        index = next;
    }
    return text;
}

SuCompletionItem completionItemFromObject(const QJsonObject& object)
{
    SuCompletionItem item;
    item.label = object.value(QStringLiteral("label")).toString().trimmed();
    item.detail = object.value(QStringLiteral("detail")).toString();
    item.kind = object.value(QStringLiteral("kind")).toInt();

    const QJsonObject textEdit = object.value(QStringLiteral("textEdit")).toObject();
    item.insertText = textEdit.value(QStringLiteral("newText")).toString();
    if (item.insertText.isEmpty())
    {
        item.insertText = object.value(QStringLiteral("insertText")).toString();
    }
    if (item.insertText.isEmpty())
    {
        item.insertText = item.label;
    }

    if (object.value(QStringLiteral("insertTextFormat")).toInt(1) == 2)
    {
        int cursorOffset = -1;
        item.insertText = expandCompletionSnippet(item.insertText, &cursorOffset);
        item.cursorOffset = cursorOffset;
    }

    item.filterText = object.value(QStringLiteral("filterText")).toString().trimmed();
    if (item.filterText.isEmpty())
    {
        item.filterText = item.label;
    }

    // Keep the server item verbatim: completionItem/resolve must send it back with `data`
    // (rust-analyzer stores the auto-import request there). A server may also send the
    // accompanying edits directly instead of deferring them to resolve.
    item.payload = object;
    item.additionalTextEdits = SuLspConversions::textEditsFromJson(object.value(QStringLiteral("additionalTextEdits")));

    return item;
}
} // namespace

QString SuLspConversions::pathToUri(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QUrl::fromLocalFile(QFileInfo { path }.absoluteFilePath()).toString(QUrl::FullyEncoded);
}

QString SuLspConversions::uriToPath(const QString& uri)
{
    if (uri.isEmpty())
    {
        return {};
    }

    const QUrl url { uri };
    if (!url.isLocalFile())
    {
        return {};
    }

    return QDir::cleanPath(url.toLocalFile());
}

SuTextPosition SuLspConversions::positionFromJson(const QJsonObject& json)
{
    return positionFromValue(json);
}

SuRange SuLspConversions::rangeFromJson(const QJsonObject& json)
{
    SuRange range;
    range.start = positionFromValue(json.value(QStringLiteral("start")).toObject());
    range.end = positionFromValue(json.value(QStringLiteral("end")).toObject());
    return range;
}

QJsonObject SuLspConversions::positionToJson(const SuTextPosition& position)
{
    QJsonObject json;
    json.insert(QStringLiteral("line"), position.line);
    json.insert(QStringLiteral("character"), position.character);
    return json;
}

QJsonObject SuLspConversions::rangeToJson(const SuRange& range)
{
    QJsonObject json;
    json.insert(QStringLiteral("start"), positionToJson(range.start));
    json.insert(QStringLiteral("end"), positionToJson(range.end));
    return json;
}

QList<SuDiagnostic> SuLspConversions::diagnosticsFromJson(const QJsonArray& array)
{
    QList<SuDiagnostic> diagnostics;
    diagnostics.reserve(array.size());

    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }

        const QJsonObject object = value.toObject();
        SuDiagnostic diagnostic;
        diagnostic.range = rangeFromJson(object.value(QStringLiteral("range")).toObject());
        diagnostic.message = object.value(QStringLiteral("message")).toString();
        diagnostic.source = object.value(QStringLiteral("source")).toString();
        diagnostic.severity = severityFromValue(object.value(QStringLiteral("severity")).toInt());

        const QJsonValue code = object.value(QStringLiteral("code"));
        if (code.isString())
        {
            diagnostic.code = code.toString();
        }
        else if (code.isDouble())
        {
            diagnostic.code = QString::number(code.toDouble());
        }

        diagnostics.append(diagnostic);
    }

    return diagnostics;
}

SuTextPosition SuLspConversions::textPosition(const QTextDocument* document, int characterOffset)
{
    if (!document)
    {
        return {};
    }

    const int lastPosition = qMax(0, document->characterCount() - 1);
    const int offset = qBound(0, characterOffset, lastPosition);
    const QTextBlock block = document->findBlock(offset);

    SuTextPosition position;
    position.line = block.blockNumber();
    position.character = offset - block.position();
    return position;
}

QList<SuDocumentHighlight> SuLspConversions::documentHighlightsFromJson(const QJsonValue& value)
{
    QList<SuDocumentHighlight> highlights;
    if (!value.isArray())
    {
        return highlights;
    }

    for (const QJsonValue& entry : value.toArray())
    {
        if (!entry.isObject())
        {
            continue;
        }

        const QJsonObject object = entry.toObject();
        SuDocumentHighlight highlight;
        highlight.range = rangeFromJson(object.value(QStringLiteral("range")).toObject());
        switch (object.value(QStringLiteral("kind")).toInt(1))
        {
        case 2:
            highlight.kind = SuDocumentHighlightKind::Read;
            break;
        case 3:
            highlight.kind = SuDocumentHighlightKind::Write;
            break;
        default:
            highlight.kind = SuDocumentHighlightKind::Text;
            break;
        }
        highlights.append(highlight);
    }
    return highlights;
}

QList<SuLocation> SuLspConversions::locationsFromJson(const QJsonValue& value)
{
    QList<SuLocation> locations;

    const auto append = [&locations](const QJsonValue& item)
    {
        if (!item.isObject())
        {
            return;
        }

        const SuLocation location = locationFromObject(item.toObject());
        if (!location.path.isEmpty())
        {
            locations.append(location);
        }
    };

    if (value.isArray())
    {
        for (const QJsonValue& item : value.toArray())
        {
            append(item);
        }
    }
    else
    {
        append(value);
    }

    return locations;
}

QList<SuTextEdit> SuLspConversions::textEditsFromJson(const QJsonValue& value)
{
    QList<SuTextEdit> edits;
    if (!value.isArray())
    {
        return edits;
    }

    for (const QJsonValue& item : value.toArray())
    {
        if (!item.isObject())
        {
            continue;
        }
        const QJsonObject object = item.toObject();
        SuTextEdit edit;
        edit.range = rangeFromJson(object.value(QStringLiteral("range")).toObject());
        edit.replacement = object.value(QStringLiteral("newText")).toString();
        edits.append(edit);
    }
    return edits;
}

SuWorkspaceEdit SuLspConversions::workspaceEditFromJson(const QJsonValue& value)
{
    SuWorkspaceEdit result;
    if (!value.isObject())
    {
        return result;
    }

    const QJsonObject object = value.toObject();
    for (const QJsonValue& item : object.value(QStringLiteral("documentChanges")).toArray())
    {
        if (!item.isObject())
        {
            continue;
        }
        const QJsonObject change = item.toObject();
        const QString path =
            uriToPath(change.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString());
        if (path.isEmpty())
        {
            continue;
        }
        SuFileEdit file;
        file.path = path;
        file.edits = textEditsFromJson(change.value(QStringLiteral("edits")));
        if (!file.edits.isEmpty())
        {
            result.append(file);
        }
    }
    if (!result.isEmpty())
    {
        return result;
    }

    const QJsonObject changes = object.value(QStringLiteral("changes")).toObject();
    for (auto it = changes.constBegin(); it != changes.constEnd(); ++it)
    {
        const QString path = uriToPath(it.key());
        if (path.isEmpty())
        {
            continue;
        }
        SuFileEdit file;
        file.path = path;
        file.edits = textEditsFromJson(it.value());
        if (!file.edits.isEmpty())
        {
            result.append(file);
        }
    }
    return result;
}

SuHover SuLspConversions::hoverFromJson(const QJsonValue& value)
{
    SuHover hover;
    if (!value.isObject())
    {
        return hover;
    }

    const QJsonObject object = value.toObject();
    QStringList parts;
    appendHoverPart(object.value(QStringLiteral("contents")), &parts, &hover.markdown);
    hover.text = parts.join(QStringLiteral("\n\n")).left(MaximumHoverBytes);
    hover.range = rangeFromJson(object.value(QStringLiteral("range")).toObject());
    return hover;
}

QList<SuCodeAction> SuLspConversions::codeActionsFromJson(const QJsonValue& value,
                                                          const CodeActionCommandHandler& commandHandler)
{
    QList<SuCodeAction> result;
    const QJsonArray array = value.toArray();
    result.reserve(array.size());
    for (const QJsonValue& entry : array)
    {
        const QJsonObject object = entry.toObject();
        const QString title = object.value(QStringLiteral("title")).toString();
        if (title.isEmpty())
        {
            continue;
        }

        SuWorkspaceEdit edit = workspaceEditFromJson(object.value(QStringLiteral("edit")));
        if (edit.isEmpty() && commandHandler)
        {
            // A CodeAction may carry no edit and a Command instead (equally as a top-level
            // string or as the nested LSP Command object). Only the provider knows whether the
            // command's arguments contain an edit, so the mapping is a callback.
            const QJsonObject commandObject = object.value(QStringLiteral("command")).toObject();
            QString commandName = object.value(QStringLiteral("command")).toString();
            QJsonArray arguments = object.value(QStringLiteral("arguments")).toArray();
            if (commandName.isEmpty())
            {
                commandName = commandObject.value(QStringLiteral("command")).toString();
                arguments = commandObject.value(QStringLiteral("arguments")).toArray();
            }
            if (!commandName.isEmpty())
            {
                edit = commandHandler(commandName, arguments);
            }
        }
        if (edit.isEmpty())
        {
            continue;
        }

        SuCodeAction action;
        action.title = title;
        action.kind = object.value(QStringLiteral("kind")).toString();
        action.preferred = object.value(QStringLiteral("isPreferred")).toBool();
        action.edit = std::move(edit);
        result.append(action);
    }
    return result;
}

QJsonObject SuLspConversions::diagnosticToJson(const SuDiagnostic& diagnostic)
{
    QJsonObject object;
    object.insert(QStringLiteral("range"), rangeToJson(diagnostic.range));
    object.insert(QStringLiteral("severity"), severityToJson(diagnostic.severity));
    if (!diagnostic.message.isEmpty())
    {
        object.insert(QStringLiteral("message"), diagnostic.message);
    }
    if (!diagnostic.code.isEmpty())
    {
        object.insert(QStringLiteral("code"), diagnostic.code);
    }
    if (!diagnostic.source.isEmpty())
    {
        object.insert(QStringLiteral("source"), diagnostic.source);
    }
    return object;
}

SuCompletionItem SuLspConversions::completionItemFromJson(const QJsonValue& value)
{
    if (!value.isObject())
    {
        return {};
    }

    const SuCompletionItem item = completionItemFromObject(value.toObject());
    return item.label.isEmpty() ? SuCompletionItem {} : item;
}

QList<SuCompletionItem> SuLspConversions::completionItemsFromJson(const QJsonValue& value)
{
    QJsonArray items;
    if (value.isObject())
    {
        items = value.toObject().value(QStringLiteral("items")).toArray();
    }
    else if (value.isArray())
    {
        items = value.toArray();
    }

    QList<SuCompletionItem> result;
    result.reserve(qMin(items.size(), MaximumCompletionItems));
    for (const QJsonValue& item : items)
    {
        if (!item.isObject())
        {
            continue;
        }

        const SuCompletionItem converted = completionItemFromObject(item.toObject());
        if (!converted.label.isEmpty())
        {
            result.append(converted);
        }
        if (result.size() >= MaximumCompletionItems)
        {
            break;
        }
    }

    return result;
}

QList<SuDocumentSymbol> SuLspConversions::documentSymbolsFromJson(const QJsonValue& value)
{
    QList<SuDocumentSymbol> symbols;
    if (!value.isArray())
    {
        return symbols;
    }

    for (const QJsonValue& item : value.toArray())
    {
        if (!item.isObject())
        {
            continue;
        }

        SuDocumentSymbol symbol;
        if (symbolFromObject(item.toObject(), 0, &symbol))
        {
            symbols.append(symbol);
        }
    }

    return symbols;
}

SuTypeHierarchyItem SuLspConversions::typeHierarchyItemFromJson(const QJsonObject& json)
{
    SuTypeHierarchyItem item;
    item.name = json.value(QStringLiteral("name")).toString();
    item.kind = json.value(QStringLiteral("kind")).toInt();
    item.detail = json.value(QStringLiteral("detail")).toString();
    item.path = uriToPath(json.value(QStringLiteral("uri")).toString());
    item.range = rangeFromJson(json.value(QStringLiteral("range")).toObject());
    item.selectionRange = rangeFromJson(json.value(QStringLiteral("selectionRange")).toObject());
    item.data = json.value(QStringLiteral("data"));
    return item;
}

QList<SuTypeHierarchyItem> SuLspConversions::typeHierarchyItemsFromJson(const QJsonValue& value)
{
    QList<SuTypeHierarchyItem> items;
    const auto append = [&items](const QJsonValue& entry)
    {
        if (!entry.isObject())
        {
            return;
        }
        const SuTypeHierarchyItem item = SuLspConversions::typeHierarchyItemFromJson(entry.toObject());
        if (!item.name.isEmpty())
        {
            items.append(item);
        }
    };

    if (value.isArray())
    {
        for (const QJsonValue& entry : value.toArray())
        {
            append(entry);
        }
    }
    else if (value.isObject())
    {
        append(value);
    }
    return items;
}

QJsonObject SuLspConversions::typeHierarchyItemToJson(const SuTypeHierarchyItem& item)
{
    QJsonObject json;
    json.insert(QStringLiteral("name"), item.name);
    json.insert(QStringLiteral("kind"), item.kind);
    if (!item.detail.isEmpty())
    {
        json.insert(QStringLiteral("detail"), item.detail);
    }
    json.insert(QStringLiteral("uri"), pathToUri(item.path));
    json.insert(QStringLiteral("range"), rangeToJson(item.range));
    json.insert(QStringLiteral("selectionRange"), rangeToJson(item.selectionRange));
    if (!item.data.isUndefined() && !item.data.isNull())
    {
        json.insert(QStringLiteral("data"), item.data);
    }
    return json;
}

int SuLspConversions::severityToJson(SuDiagnosticSeverity severity)
{
    return static_cast<int>(severity);
}

QT_END_NAMESPACE
