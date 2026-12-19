// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

class SuCppOutlineMetadata;

/**
 * @class SuCppOutlineHeaderCache
 * @brief The parsed include headers of the Outline, keyed by canonical path and mtime.
 *
 * @details The class index asks for the headers of the current source on every Outline refresh,
 * and the same headers usually answer the next refresh too. A cached entry is reused only while
 * the file's mtime is unchanged; a rewritten header is re-read and re-parsed. Entries are held by
 * shared_ptr, so an eviction never frees a header the running refresh still points at. The cache
 * is bounded (LRU) because a project can include far more headers than one Outline pass needs.
 */
class SuCppOutlineHeaderCache
{
public:
    using MetadataPtr = std::shared_ptr<const SuCppOutlineMetadata>;

    explicit SuCppOutlineHeaderCache(int capacity = 32);

    /**
     * @brief The parsed header at @p path, or nullptr.
     * @details Returns nullptr for a missing/unreadable file, a file above the size limit, or a
     * text that cannot be parsed. Those outcomes are not cached, so a transient failure retries.
     */
    MetadataPtr metadataFor(const QString& path);

    void clear();

    /// The number of cached headers; exposed for tests.
    int size() const;

private:
    struct Entry
    {
        MetadataPtr metadata;
        qint64 modified { 0 };
    };

    void touch(const QString& key);
    void insert(const QString& key, Entry entry);

    int mCapacity;
    QHash<QString, Entry> mEntries;
    QList<QString> mOrder; // most recently used first
};

QT_END_NAMESPACE
