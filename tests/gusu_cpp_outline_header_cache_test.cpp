// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCppOutlineHeaderCache: (path, mtime) reuse, rewrite invalidation, LRU eviction and skip rules.

#include "SuCppOutlineHeaderCache.h"
#include "SuCppOutlineMetadata.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileDevice>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

/// Moves the modification time forward, so a rewrite is never hidden by a coarse timestamp.
bool touchFuture(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadWrite))
    {
        return false;
    }
    return file.setFileTime(QDateTime::currentDateTime().addSecs(5), QFileDevice::FileModificationTime);
}

QString firstName(const SuCppOutlineMetadata& metadata)
{
    return metadata.classes().isEmpty() ? QString {} : metadata.classes().first().name;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-outline-header-cache-test"));

    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("the temporary directory exists"));
    if (!directory.isValid())
    {
        return 1;
    }

    const QString header = directory.filePath(QStringLiteral("Header.h"));
    check(writeFile(header, QByteArray { "class Alpha {};\n" }), QStringLiteral("the header is written"));

    SuCppOutlineHeaderCache cache { 8 };
    const SuCppOutlineHeaderCache::MetadataPtr first = cache.metadataFor(header);
    check(first != nullptr && first->isAvailable(), QStringLiteral("the header parses"));
    check(first != nullptr && firstName(*first) == QStringLiteral("Alpha"),
          QStringLiteral("the parsed header carries its class"));
    check(cache.size() == 1, QStringLiteral("the parsed header is cached"));

    const SuCppOutlineHeaderCache::MetadataPtr again = cache.metadataFor(header);
    check(again == first, QStringLiteral("an unchanged header is served from the cache"));
    check(first != nullptr && first->text().contains(QStringLiteral("class Alpha")),
          QStringLiteral("the cached metadata exposes its text for the include walk"));

    // A rewrite with a later mtime must not reuse the old parse.
    check(writeFile(header, QByteArray { "class Beta {};\n" }), QStringLiteral("the header is rewritten"));
    check(touchFuture(header), QStringLiteral("the header mtime moves forward"));
    const SuCppOutlineHeaderCache::MetadataPtr rewritten = cache.metadataFor(header);
    check(rewritten != first, QStringLiteral("a changed mtime re-parses the header"));
    check(rewritten != nullptr && firstName(*rewritten) == QStringLiteral("Beta"),
          QStringLiteral("the rewritten header is reflected"));
    check(cache.size() == 1, QStringLiteral("the rewritten header replaces the cached entry"));

    // LRU: with capacity one, asking for a second header evicts the first.
    const QString secondHeader = directory.filePath(QStringLiteral("Second.h"));
    check(writeFile(secondHeader, QByteArray { "class Gamma {};\n" }), QStringLiteral("the second header is written"));
    SuCppOutlineHeaderCache small { 1 };
    const SuCppOutlineHeaderCache::MetadataPtr alpha = small.metadataFor(header);
    const SuCppOutlineHeaderCache::MetadataPtr gamma = small.metadataFor(secondHeader);
    check(alpha != nullptr && gamma != nullptr, QStringLiteral("both headers parse through the small cache"));
    check(small.size() == 1, QStringLiteral("the capacity of one keeps a single entry"));
    const SuCppOutlineHeaderCache::MetadataPtr alphaAgain = small.metadataFor(header);
    check(alphaAgain != alpha, QStringLiteral("the least recently used header was evicted"));
    check(alphaAgain != nullptr && firstName(*alphaAgain) == QStringLiteral("Beta"),
          QStringLiteral("the evicted header parses again from disk"));

    // Failures are not cached: they may be transient.
    check(cache.metadataFor(directory.filePath(QStringLiteral("Missing.h"))) == nullptr,
          QStringLiteral("a missing header is rejected"));
    const QString emptyHeader = directory.filePath(QStringLiteral("Empty.h"));
    check(writeFile(emptyHeader, QByteArray {}), QStringLiteral("the empty header is written"));
    check(cache.metadataFor(emptyHeader) == nullptr, QStringLiteral("an empty header is rejected"));

    cache.clear();
    check(cache.size() == 0, QStringLiteral("clear drops every cached header"));

    return failures == 0 ? 0 : 1;
}
