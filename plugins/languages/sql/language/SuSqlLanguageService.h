// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLanguageService.h"

#include <QHash>
#include <QList>
#include <QStringList>

QT_BEGIN_NAMESPACE

struct SuSqlColumnInfo
{
    QString name;
    QString type;
    QString definition;
    QString path;
    SuRange nameRange;
    SuRange range;
};

struct SuSqlObjectInfo
{
    enum class Kind
    {
        Table,
        View,
        Index,
        Function,
        Procedure,
        Trigger,
        Other
    };

    Kind kind { Kind::Other };
    QString kindName;
    QString schema;
    QString name;
    QString path;
    SuRange nameRange;
    SuRange range;
    QList<SuSqlColumnInfo> columns;

    QString fullName() const
    {
        return schema.isEmpty() ? name : schema + QLatin1Char('.') + name;
    }
};

/**
 * @class SuSqlLanguageService
 * @brief Project-local SQL language intelligence without a database connection or server process.
 *
 * @details The service indexes CREATE statements from the `.sql` files of the project that owns
 * the requested document (or the document's directory outside a project). Open editor text wins
 * over the on-disk copy, so unsaved DDL changes are visible to completion and hover. All answers
 * are produced from immutable copies of the index and scheduled asynchronously, matching the
 * request-token contract of SuLanguageService.
 *
 * The SQL service is deliberately offline: there are no dialect settings, database
 * connections, query execution, diagnostics or formatting. The parsed schema is the project's
 * own DDL and the identifier vocabulary is generic SQL rather than a specific server's catalog.
 */
class SuSqlLanguageService : public SuLanguageService
{
    Q_OBJECT
public:
    explicit SuSqlLanguageService(QObject* parent = nullptr);
    ~SuSqlLanguageService() override = default;

    QString serviceName() const override;
    bool isAvailable() const override;
    QString statusText() const override;

    void ensureDocumentOpen(const QString& path, const QString& text, int version) override;
    void didChange(const QString& path, const QString& text, int version) override;
    void didSave(const QString& path) override;
    void didClose(const QString& path) override;
    void filesChangedOnDisk(const QStringList& paths) override;

    quint64 requestHover(const QString& path, const SuTextPosition& position) override;
    quint64 requestDefinition(const QString& path, const SuTextPosition& position) override;
    quint64 requestDocumentSymbols(const QString& path) override;
    quint64 requestCompletion(const QString& path, const SuTextPosition& position) override;
    quint64 requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration) override;
    quint64 requestRename(const QString& path, const SuTextPosition& position, const QString& newName) override;
    quint64 requestFormatting(const QString& path) override;
    quint64 requestRangeFormatting(const QString& path, const SuRange& range) override;
    quint64 requestCodeActions(const QString& path, const SuRange& range) override;

private:
    void markIndexDirty();
    void ensureIndex(const QString& path);
    QString documentText(const QString& path) const;
    QList<SuSqlObjectInfo> parseFile(const QString& path, const QString& text) const;
    QString indexRootFor(const QString& path) const;
    QStringList sqlFilesUnder(const QString& root) const;
    QList<int> findObjectIndexes(const QString& name, const QString& schema = {}) const;
    int findColumnIndex(int objectIndex, const QString& name) const;
    QString statementAround(const QString& text, int offset, int* start, int* end) const;
    QHash<QString, QString> aliasesForStatement(const QString& statement, QStringList* tables) const;
    SuHover buildHover(const QString& path, const QString& text, const SuTextPosition& position) const;
    QList<SuLocation> buildDefinition(const QString& path, const QString& text, const SuTextPosition& position) const;
    QList<SuCompletionItem>
    buildCompletion(const QString& path, const QString& text, const SuTextPosition& position) const;
    QList<SuDocumentSymbol> buildDocumentSymbols(const QString& path, const QString& text) const;

    QHash<QString, QString> mOpenDocs;
    QString mIndexRoot;
    bool mIndexDirty { true };
    QList<SuSqlObjectInfo> mObjects;
    quint64 mNextToken { 1 };
};

QT_END_NAMESPACE
