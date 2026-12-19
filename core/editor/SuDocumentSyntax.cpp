// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDocumentSyntax.h"

#include <tree_sitter/api.h>

#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QTextDocument>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
struct QueryCacheKey
{
    const TSLanguage* language { nullptr };
    QString purpose;
    QByteArray source;

    bool operator==(const QueryCacheKey& other) const
    {
        return language == other.language && purpose == other.purpose && source == other.source;
    }
};

size_t qHash(const QueryCacheKey& key, size_t seed = 0) noexcept
{
    return qHashMulti(seed, key.language, key.purpose, key.source);
}

struct CompiledQueryCache
{
    QMutex mutex;
    QHash<QueryCacheKey, TSQuery*> queries;
};

CompiledQueryCache& compiledQueryCache()
{
    // Query compilation is the expensive part of opening a document (the C++ highlights query
    // takes hundreds of milliseconds per session); sharing the result keeps session restore of
    // many editors linear in parsing instead of recompiling the same query for every tab. The
    // cache lives for the process lifetime because other sessions may still hold a TSQuery*.
    static CompiledQueryCache cache;
    return cache;
}
} // namespace

SuDocumentSyntax::SuDocumentSyntax(QTextDocument* document, SuTreeSitterLanguage language, QObject* parent) :
    QObject { parent },
    mLanguage { std::move(language) },
    mTree { mLanguage.language(), mLanguage.sourceNormalizer },
    mDocument { document }
{
    if (!mDocument)
    {
        return;
    }
    if (!mLanguage.isValid())
    {
        qWarning().noquote() << "SuDocumentSyntax: the language descriptor is incomplete";
        return;
    }
    if (!mTree.isAvailable())
    {
        qWarning().noquote() << "SuDocumentSyntax: no usable" << mLanguage.id << "grammar";
        return;
    }

    // A UTF-16 code unit maps to at least one UTF-8 byte. Reject a clearly oversized document
    // before copying the whole text out of the QTextDocument just to find the cap.
    if (mLanguage.sizeLimit >= 0 && qMax(0, mDocument->characterCount() - 1) > mLanguage.sizeLimit)
    {
        mSizeCapped = true;
        return;
    }

    // Over the byte cap is the normal large-document path, so it stays silent.
    if (!mTree.reset(mDocument->toPlainText(), mLanguage.sizeLimit))
    {
        mSizeCapped = mTree.lastResetHitLimit();
        return;
    }

    mAvailable = true;
    QObject::connect(mDocument, &QTextDocument::contentsChange, this, &SuDocumentSyntax::handleContentsChange);
}

SuDocumentSyntax::~SuDocumentSyntax()
{
    // Compiled queries belong to the process-wide cache; this session only holds handles.
    mQueries.clear();
}

bool SuDocumentSyntax::isAvailable() const
{
    return mAvailable && mTree.isAvailable() && mTree.tree() != nullptr;
}

bool SuDocumentSyntax::isSizeCapped() const
{
    return mSizeCapped;
}

const SuTreeSitterLanguage& SuDocumentSyntax::language() const
{
    return mLanguage;
}

const SuSyntaxTree* SuDocumentSyntax::tree() const
{
    return mAvailable ? &mTree : nullptr;
}

quint64 SuDocumentSyntax::generation() const
{
    return mGeneration;
}

TSQuery* SuDocumentSyntax::query(const QString& purpose)
{
    if (const auto it = mQueries.constFind(purpose); it != mQueries.cend())
    {
        return it.value();
    }

    if (!mAvailable)
    {
        mQueries.insert(purpose, nullptr);
        return nullptr;
    }

    const QByteArray source = mLanguage.query(purpose);
    if (source.isEmpty())
    {
        qWarning().noquote() << "SuDocumentSyntax: language" << mLanguage.id << "has no" << purpose << "query";
        mQueries.insert(purpose, nullptr);
        return nullptr;
    }

    const QueryCacheKey key { mLanguage.language(), purpose, source };
    CompiledQueryCache& cache = compiledQueryCache();
    QMutexLocker locker { &cache.mutex };
    if (const auto it = cache.queries.constFind(key); it != cache.queries.cend())
    {
        mQueries.insert(purpose, it.value());
        return it.value();
    }

    uint32_t errorOffset = 0;
    TSQueryError error = TSQueryErrorNone;
    TSQuery* compiled = ts_query_new(mLanguage.language(), source.constData(), static_cast<uint32_t>(source.size()),
                                     &errorOffset, &error);
    if (!compiled)
    {
        qWarning().noquote() << "SuDocumentSyntax:" << purpose << "query for" << mLanguage.id << "is invalid at byte"
                             << errorOffset << "error" << static_cast<int>(error);
    }

    cache.queries.insert(key, compiled);
    mQueries.insert(purpose, compiled);
    return compiled;
}

void SuDocumentSyntax::handleContentsChange(int position, int removed, int added)
{
    if (!mAvailable || !mDocument)
    {
        return;
    }
    if (removed == 0 && added == 0)
    {
        // QSyntaxHighlighter emits this while detaching or re-formatting; there is no text edit.
        return;
    }

    const QString fullText = mDocument->toPlainText();
    mTree.applyEdit(position, removed, fullText.mid(position, added), fullText);
    ++mGeneration;
    emit changed(mGeneration);
}

QT_END_NAMESPACE
