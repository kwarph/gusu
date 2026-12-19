// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppOutlineHeaderCache.h"

#include "SuCppOutlineMetadata.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
/// The same per-file ceiling the find-in-files scanner and the old inline parse used.
constexpr qint64 kMaxHeaderBytes = 1024 * 1024;
} // namespace

SuCppOutlineHeaderCache::SuCppOutlineHeaderCache(int capacity) :
    mCapacity { qMax(1, capacity) }
{
}

SuCppOutlineHeaderCache::MetadataPtr SuCppOutlineHeaderCache::metadataFor(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    const QFileInfo info { path };
    if (!info.exists() || !info.isFile() || info.size() > kMaxHeaderBytes)
    {
        return {};
    }

    const QString canonical = info.canonicalFilePath();
    const QString key = canonical.isEmpty() ? info.absoluteFilePath() : canonical;
    const qint64 modified = info.lastModified().toMSecsSinceEpoch();

    if (const auto it = mEntries.constFind(key); it != mEntries.cend() && it->modified == modified)
    {
        touch(key);
        return it->metadata;
    }

    QFile file { key };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }

    const QByteArray bytes = file.readAll();
    if (bytes.isEmpty() || bytes.contains('\0'))
    {
        return {};
    }

    const QString text = QString::fromUtf8(bytes);
    if (text.isEmpty())
    {
        return {};
    }

    auto metadata = std::make_shared<const SuCppOutlineMetadata>(text);
    if (!metadata->isAvailable())
    {
        return {};
    }

    insert(key, Entry { metadata, modified });
    return metadata;
}

void SuCppOutlineHeaderCache::clear()
{
    mEntries.clear();
    mOrder.clear();
}

int SuCppOutlineHeaderCache::size() const
{
    return mEntries.size();
}

void SuCppOutlineHeaderCache::touch(const QString& key)
{
    mOrder.removeOne(key);
    mOrder.prepend(key);
}

void SuCppOutlineHeaderCache::insert(const QString& key, Entry entry)
{
    mEntries.insert(key, std::move(entry));
    touch(key);

    while (!mOrder.isEmpty() && mEntries.size() > mCapacity)
    {
        mEntries.remove(mOrder.takeLast());
    }
}

QT_END_NAMESPACE
