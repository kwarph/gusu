// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTreeSitterHighlighter.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterLanguage.h"

#include <tree_sitter/api.h>

#include <QTextBlock>
#include <QTextDocument>

QT_BEGIN_NAMESPACE

namespace
{
/// Spans overlap (a whole preprocessor line and its include string, a field and its method
/// capture, ...); the explicit rank makes the result deterministic instead of depending on
/// query and match order.
int rolePriority(SuHighlightRole role)
{
    switch (role)
    {
    case SuHighlightRole::Comment:
        return 100;
    case SuHighlightRole::String:
        return 95;
    case SuHighlightRole::Macro:
        return 90;
    case SuHighlightRole::Keyword:
        return 80;
    case SuHighlightRole::Type:
        return 75;
    case SuHighlightRole::Number:
        return 70;
    case SuHighlightRole::Preprocessor:
        return 65;
    case SuHighlightRole::Field:
        // JSON and YAML keys are string nodes with an additional property/field capture.
        // The specific key role has to outrank the generic string role there.
        return 97;
    case SuHighlightRole::Function:
        // A C++ member call carries both the field and the function capture; the method name
        // stays a function while JSON/YAML key/string overlaps stay fields.
        return 98;
    case SuHighlightRole::Builtin:
        return 50;
    case SuHighlightRole::Namespace:
        return 45;
    case SuHighlightRole::Variable:
        return 40;
    case SuHighlightRole::Operator:
        return 30;
    default:
        return 0;
    }
}
} // namespace

class SuTreeSitterHighlighterPrivate
{
public:
    struct Span
    {
        int start { 0 };
        int length { 0 };
        SuHighlightRole role { SuHighlightRole::Normal };
    };

    explicit SuTreeSitterHighlighterPrivate(SuTreeSitterHighlighter* interface);

    void rebuildSpans();
    void handleSyntaxChanged(quint64 generation);

public:
    SuTreeSitterHighlighter* owner;

    QPointer<SuDocumentSyntax> syntax;
    TSQuery* query { nullptr };
    QVector<SuHighlightRole> captureRoles;
    QVector<QList<Span>> spans;
    bool spansDirty { true };
};

// -----------------------------------------------------------------------------

SuTreeSitterHighlighter::SuTreeSitterHighlighter(QTextDocument* document, SuDocumentSyntax* syntax) :
    SuHighlighter { document }, impl { new SuTreeSitterHighlighterPrivate { this } }
{
    impl->syntax = syntax;
    if (!impl->syntax || !impl->syntax->isAvailable())
    {
        return;
    }

    impl->query = impl->syntax->query(QStringLiteral("highlights"));
    if (!impl->query)
    {
        return;
    }

    const uint32_t captureCount = ts_query_capture_count(impl->query);
    impl->captureRoles.resize(static_cast<int>(captureCount));
    for (uint32_t index = 0; index < captureCount; ++index)
    {
        uint32_t nameLength = 0;
        const char* name = ts_query_capture_name_for_id(impl->query, index, &nameLength);
        impl->captureRoles[static_cast<int>(index)] =
            name ? suTreeSitterCaptureRole(QString::fromLatin1(name, static_cast<int>(nameLength)),
                                           impl->syntax->language().captureRoles) :
                   SuHighlightRole::Normal;
    }

    connect(impl->syntax, &SuDocumentSyntax::changed, this, [this](quint64 generation)
    {
        impl->handleSyntaxChanged(generation);
    });
}

SuTreeSitterHighlighter::~SuTreeSitterHighlighter()
{
    // The session normally outlives this object, but the editor tears its syntax session down
    // before the document that owns this highlighter. The QPointer is null then, and
    // disconnect() would warn about the nullptr sender.
    if (impl->syntax)
    {
        QObject::disconnect(impl->syntax, nullptr, this, nullptr);
    }

    delete impl;
}

bool SuTreeSitterHighlighter::isAvailable() const
{
    return impl->syntax && impl->syntax->isAvailable() && impl->query != nullptr;
}

QString SuTreeSitterHighlighter::languageId() const
{
    return impl->syntax ? impl->syntax->language().id : QString {};
}

SuHighlightRole
SuTreeSitterHighlighter::refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const
{
    Q_UNUSED(nodeType)
    Q_UNUSED(text)
    return role;
}

void SuTreeSitterHighlighter::highlightBlock(const QString& text)
{
    Q_UNUSED(text)

    if (!isAvailable())
    {
        return;
    }

    if (impl->spansDirty)
    {
        impl->rebuildSpans();
    }

    const int blockNumber = currentBlock().blockNumber();
    if (blockNumber < 0 || blockNumber >= impl->spans.size())
    {
        return;
    }

    for (const auto& span : impl->spans.at(blockNumber))
    {
        setRoleFormat(span.start, span.length, span.role);
    }
    SuHighlighter::highlightBlock(text);
}

// -----------------------------------------------------------------------------

SuTreeSitterHighlighterPrivate::SuTreeSitterHighlighterPrivate(SuTreeSitterHighlighter* interface) :
    owner { interface }
{
}

void SuTreeSitterHighlighterPrivate::rebuildSpans()
{
    spansDirty = false;
    spans.clear();

    if (!owner->isAvailable())
    {
        return;
    }

    const SuSyntaxTree* tree = syntax->tree();
    if (!tree || !tree->tree())
    {
        return;
    }

    QTextDocument* document = owner->document();
    const int blockCount = document->blockCount();
    QVector<QVector<SuHighlightRole>> roles(blockCount);

    const auto applySpan = [document, &roles](int start, int end, SuHighlightRole role)
    {
        if (role == SuHighlightRole::Normal || end <= start)
        {
            return;
        }

        QTextBlock block = document->findBlock(start);
        while (block.isValid() && block.position() < end)
        {
            const int blockNumber = block.blockNumber();
            if (blockNumber < 0 || blockNumber >= roles.size())
            {
                break;
            }

            const int contentLength = qMax(0, block.length() - 1);
            QVector<SuHighlightRole>& blockRoles = roles[blockNumber];
            if (blockRoles.size() < contentLength)
            {
                blockRoles.resize(contentLength, SuHighlightRole::Normal);
            }

            const int from = qBound(0, qMax(start, block.position()) - block.position(), contentLength);
            const int to = qBound(0, qMin(end, block.position() + contentLength) - block.position(), contentLength);
            for (int position = from; position < to; ++position)
            {
                if (rolePriority(role) >= rolePriority(blockRoles.at(position)))
                {
                    blockRoles[position] = role;
                }
            }

            block = block.next();
        }
    };

    TSQueryCursor* cursor = ts_query_cursor_new();
    if (!cursor)
    {
        return;
    }

    ts_query_cursor_exec(cursor, query, ts_tree_root_node(tree->tree()));

    const bool refineRoles = syntax->language().refineCaptureRoles;
    bool documentTextLoaded = false;
    QString documentText;

    TSQueryMatch match;
    while (ts_query_cursor_next_match(cursor, &match))
    {
        for (uint32_t index = 0; index < match.capture_count; ++index)
        {
            const TSQueryCapture& capture = match.captures[index];
            const int start = tree->utf16PositionFromByte(ts_node_start_byte(capture.node));
            const int end = tree->utf16PositionFromByte(ts_node_end_byte(capture.node));
            SuHighlightRole role = captureRoles.value(static_cast<int>(capture.index), SuHighlightRole::Normal);
            if (refineRoles)
            {
                if (!documentTextLoaded)
                {
                    documentText = document->toPlainText();
                    documentTextLoaded = true;
                }
                role = owner->refineCaptureRole(QString::fromLatin1(ts_node_type(capture.node)),
                                                documentText.mid(start, end - start), role);
            }
            if (role == SuHighlightRole::Normal)
            {
                continue;
            }

            applySpan(start, end, role);
        }
    }

    ts_query_cursor_delete(cursor);

    // Tokens neutralized for the parser (Qt macros) are invisible to the query; paint their
    // original text as macros. Comment and string spans outrank Macro, so a macro name inside
    // prose or a literal stays a comment or string.
    for (const QPair<quint32, quint32>& range : tree->normalizedRanges())
    {
        const int start = tree->utf16PositionFromByte(range.first);
        const int end = tree->utf16PositionFromByte(range.second);
        applySpan(start, end, SuHighlightRole::Macro);
    }

    spans.resize(blockCount);
    for (int blockNumber = 0; blockNumber < blockCount; ++blockNumber)
    {
        const QVector<SuHighlightRole>& blockRoles = roles.at(blockNumber);
        int position = 0;
        while (position < blockRoles.size())
        {
            const SuHighlightRole role = blockRoles.at(position);
            if (role == SuHighlightRole::Normal)
            {
                ++position;
                continue;
            }

            int end = position + 1;
            while (end < blockRoles.size() && blockRoles.at(end) == role)
            {
                ++end;
            }
            spans[blockNumber].append(Span { position, end - position, role });
            position = end;
        }
    }
}

void SuTreeSitterHighlighterPrivate::handleSyntaxChanged(quint64 generation)
{
    Q_UNUSED(generation)

    spansDirty = true;
    owner->rehighlight();
}

QT_END_NAMESPACE
