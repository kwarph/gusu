// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSearchTypes.h"

#include <QHash>
#include <QMetaType>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <functional>

QT_BEGIN_NAMESPACE

/**
 * @struct SuFindInFilesScanBudget
 * @brief Shared counters for one scan, or for the parallel units of one engine run.
 */
struct SuFindInFilesScanBudget
{
    std::atomic<int> found { 0 };
    std::atomic<int> skipped { 0 };
    std::atomic_bool truncated { false };
};

/**
 * @struct SuFindInFilesQuery
 * @brief One Find in Files scan request, built by the dialog/controller on the GUI thread.
 *
 * @details The scanner is language-neutral and never touches a project manager, a view or a
 * language service. Roots, exact files, excluded build directories and buffer overrides are
 * already snapshotted; display paths are filled later by the controller.
 */
struct SuFindInFilesQuery
{
    QString pattern;
    bool caseSensitive { false };
    bool wholeWords { false };
    bool regex { false };            // single-line regular expression matching
    QStringList roots;               // directories to traverse
    QStringList files;               // exact files to scan in addition to (or instead of) roots
    QStringList excludedDirectories; // exact build/output directories from project settings
    QStringList includeGlobs;
    QStringList excludeGlobs;
    QHash<QString, QString> bufferOverrides;
    /// Absolute path -> fallback encoding for disk files. Empty keeps strict UTF-8. The resolver
    /// must be safe to call from the scan threads; the controller captures a project-rule snapshot.
    std::function<QString(const QString&)> encodingForPath;
    qint64 maxFileBytes { 8LL * 1024 * 1024 };
    int maxMatches { 20000 };
    int batchSize { 200 };
    int batchIntervalMs { 100 };
    int workerThreads { 0 }; // 0 = automatic (at most four)
};

/**
 * @struct SuFindInFilesFinish
 * @brief The scanner's final status plus the number of files it actually parsed.
 */
struct SuFindInFilesFinish
{
    SuSearchEnd end;
    int filesScanned { 0 };
};

/**
 * @class SuFindInFilesScanner
 * @brief The synchronous, language-neutral file scan behind Find in Files.
 *
 * @details Traverses the roots in deterministic order, applies fixed and configured ignores,
 * decodes files with the query's path-encoding resolver (UTF-8 when none is supplied; BOM
 * allowed, undecodable files skipped), detects binary files from a NUL byte in the first
 * 8 KiB unless the effective encoding is UTF-16/UTF-32, and reports matches in batches.
 * Cancellation is cooperative: the caller passes a predicate the scanner checks per file, per
 * line and per batch. The scanner never groups or deduplicates; the results model does that.
 */
class SuFindInFilesScanner
{
public:
    using BatchHandler = std::function<void(const QList<SuSearchMatch>&)>;
    using CancelHandler = std::function<bool()>;

    SuFindInFilesFinish scan(const SuFindInFilesQuery& query,
                             const BatchHandler& onBatch,
                             const CancelHandler& isCancelled = {},
                             SuFindInFilesScanBudget* budget = nullptr) const;
};

/**
 * @class SuFindInFilesEngine
 * @brief The QObject worker that runs SuFindInFilesScanner on its own thread.
 *
 * @details requestCancel() is thread-safe; execute() runs in the worker thread and emits
 * batchReady()/finished() back to the GUI thread through queued connections. One engine
 * belongs to one search.
 */
class SuFindInFilesEngine : public QObject
{
    Q_OBJECT
public:
    explicit SuFindInFilesEngine(QObject* parent = nullptr);
    ~SuFindInFilesEngine() override;

    /// Thread-safe: asks execute() to stop at its next check point.
    void requestCancel();

    /// Thread-safe: clears the flag before a new search is queued. The controller calls it
    /// before startRequested(), so a Cancel pressed while the query is still in the event
    /// queue cannot be lost by the worker resetting the flag when it begins.
    void resetCancel();

    bool isCancelRequested() const;

public slots:
    void execute(const SuFindInFilesQuery& query);

signals:
    void batchReady(const QList<SuSearchMatch>& batch);
    void finished(const SuFindInFilesFinish& finish);

private:
    std::atomic_bool mCancelled { false };
};

Q_DECLARE_METATYPE(SuFindInFilesFinish)

QT_END_NAMESPACE
