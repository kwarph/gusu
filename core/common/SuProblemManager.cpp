// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProblemManager.h"

QT_BEGIN_NAMESPACE

class SuProblemManagerPrivate
{
public:
    explicit SuProblemManagerPrivate(SuProblemManager* interface);

    QString keyFor(const QString& ownerId, SuProblem& problem) const;
    void removeOwnerInternal(const QString& ownerId, SuProblemsChange& change);
    void removeKeys(const QStringList& keys, SuProblemsChange& change);
    static bool sameRecord(const SuProblem& lhs, const SuProblem& rhs);

public:
    SuProblemManager* owner;
    QMap<QString, SuProblem> problems;
    QHash<QString, QSet<QString>> byOwner;
    quint64 revision { 0 };
};

// -----------------------------------------------------------------------------

Q_GLOBAL_STATIC(SuProblemManager, problemManagerInstance);

SuProblemManager* SuProblemManager::instance()
{
    return problemManagerInstance;
}

SuProblemManager::SuProblemManager(QObject* parent) :
    QObject { parent }, impl { new SuProblemManagerPrivate { this } }
{
}

SuProblemManager::~SuProblemManager()
{
    delete impl;
}

quint64 SuProblemManager::revision() const
{
    return impl->revision;
}

SuProblemsSnapshot SuProblemManager::snapshot() const
{
    SuProblemsSnapshot snapshot;
    snapshot.problems = impl->problems.values();
    snapshot.revision = impl->revision;
    return snapshot;
}

void SuProblemManager::replaceProblems(const QString& ownerId, const QList<SuProblem>& problems)
{
    SuProblemsChange change;

    QMap<QString, SuProblem> prepared;
    for (const SuProblem& problem : problems)
    {
        SuProblem copy = problem;
        const QString key = impl->keyFor(ownerId, copy);
        prepared.insert(key, copy);
    }

    const QSet<QString> oldKeys = impl->byOwner.value(ownerId);
    QSet<QString> newKeys;
    for (auto it = prepared.cbegin(); it != prepared.cend(); ++it)
    {
        newKeys.insert(it.key());
        const auto existing = impl->problems.find(it.key());
        if (existing == impl->problems.end())
        {
            impl->problems.insert(it.key(), it.value());
            change.added.append(it.value());
        }
        else if (!impl->sameRecord(existing.value(), it.value()))
        {
            existing.value() = it.value();
            change.updated.append(it.value());
        }
    }

    for (const QString& key : oldKeys)
    {
        if (newKeys.contains(key))
        {
            continue;
        }
        impl->problems.remove(key);
        change.removedIds.append(key);
    }

    if (newKeys.isEmpty())
    {
        impl->byOwner.remove(ownerId);
    }
    else
    {
        impl->byOwner.insert(ownerId, newKeys);
    }

    commit(change);
}

void SuProblemManager::addProblems(const QString& ownerId, const QList<SuProblem>& problems)
{
    if (problems.isEmpty())
    {
        return;
    }

    SuProblemsChange change;
    for (SuProblem problem : problems)
    {
        const QString key = impl->keyFor(ownerId, problem);
        const auto existing = impl->problems.find(key);
        if (existing == impl->problems.end())
        {
            impl->problems.insert(key, problem);
            impl->byOwner[ownerId].insert(key);
            change.added.append(problem);
        }
        else if (!impl->sameRecord(existing.value(), problem))
        {
            existing.value() = problem;
            change.updated.append(problem);
        }
    }

    commit(change);
}

void SuProblemManager::removeProblems(const QString& ownerId)
{
    SuProblemsChange change;
    impl->removeOwnerInternal(ownerId, change);
    commit(change);
}

void SuProblemManager::removeBuildProblems(const QString& projectName)
{
    const QString prefix = QStringLiteral("build/%1/").arg(projectName);
    QStringList owners;
    for (auto it = impl->byOwner.cbegin(); it != impl->byOwner.cend(); ++it)
    {
        if (it.key().startsWith(prefix))
        {
            owners.append(it.key());
        }
    }

    SuProblemsChange change;
    for (const QString& owner : owners)
    {
        impl->removeOwnerInternal(owner, change);
    }
    commit(change);
}

void SuProblemManager::clearProject(const QString& projectName)
{
    QStringList keys;
    for (auto it = impl->problems.cbegin(); it != impl->problems.cend(); ++it)
    {
        if (it.value().projectName == projectName)
        {
            keys.append(it.key());
        }
    }

    SuProblemsChange change;
    impl->removeKeys(keys, change);
    commit(change);
}

void SuProblemManager::clearFile(const QString& path)
{
    QStringList keys;
    for (auto it = impl->problems.cbegin(); it != impl->problems.cend(); ++it)
    {
        if (it.value().path == path)
        {
            keys.append(it.key());
        }
    }

    SuProblemsChange change;
    impl->removeKeys(keys, change);
    commit(change);
}

void SuProblemManager::clearAll()
{
    SuProblemsChange change;
    change.removedIds = impl->problems.keys();
    impl->problems.clear();
    impl->byOwner.clear();
    commit(change);
}

QList<SuProblem> SuProblemManager::problemsForFile(const QString& path) const
{
    QList<SuProblem> result;
    for (const SuProblem& problem : impl->problems)
    {
        if (problem.path == path)
        {
            result.append(problem);
        }
    }
    return result;
}

QList<SuProblem> SuProblemManager::problemsForProject(const QString& projectName) const
{
    QList<SuProblem> result;
    for (const SuProblem& problem : impl->problems)
    {
        if (problem.projectName == projectName)
        {
            result.append(problem);
        }
    }
    return result;
}

int SuProblemManager::problemCount(const QString& projectName) const
{
    if (projectName.isEmpty())
    {
        return impl->problems.size();
    }

    int count = 0;
    for (const SuProblem& problem : impl->problems)
    {
        if (problem.projectName == projectName)
        {
            ++count;
        }
    }
    return count;
}

QPair<int, int> SuProblemManager::counts(const QString& projectName) const
{
    int errors = 0;
    int warnings = 0;
    for (const SuProblem& problem : impl->problems)
    {
        if (!projectName.isEmpty() && problem.projectName != projectName)
        {
            continue;
        }

        if (problem.severity == SuProblemSeverity::Error)
        {
            ++errors;
        }
        else if (problem.severity == SuProblemSeverity::Warning)
        {
            ++warnings;
        }
    }
    return { errors, warnings };
}

void SuProblemManager::commit(SuProblemsChange& change)
{
    if (change.added.isEmpty() && change.updated.isEmpty() && change.removedIds.isEmpty())
    {
        return;
    }

    change.revision = ++impl->revision;
    emit changed(change);
}

// -----------------------------------------------------------------------------

SuProblemManagerPrivate::SuProblemManagerPrivate(SuProblemManager* interface) :
    owner { interface }
{
}

QString SuProblemManagerPrivate::keyFor(const QString& ownerId, SuProblem& problem) const
{
    QString localId = problem.id;
    if (localId.isEmpty())
    {
        localId = QStringLiteral("%1:%2:%3:%4:%5")
                      .arg(problem.path)
                      .arg(problem.line)
                      .arg(problem.column)
                      .arg(problem.code, problem.message);
    }

    problem.ownerId = ownerId;
    problem.id = ownerId + QLatin1Char('|') + localId;
    return problem.id;
}

void SuProblemManagerPrivate::removeOwnerInternal(const QString& ownerId, SuProblemsChange& change)
{
    const auto it = byOwner.find(ownerId);
    if (it == byOwner.end())
    {
        return;
    }

    for (const QString& key : it.value())
    {
        if (problems.remove(key) > 0)
        {
            change.removedIds.append(key);
        }
    }
    byOwner.erase(it);
}

void SuProblemManagerPrivate::removeKeys(const QStringList& keys, SuProblemsChange& change)
{
    for (const QString& key : keys)
    {
        const auto it = problems.find(key);
        if (it == problems.end())
        {
            continue;
        }

        const QString ownerId = it->ownerId;
        problems.erase(it);
        change.removedIds.append(key);

        const auto ownerIt = byOwner.find(ownerId);
        if (ownerIt != byOwner.end())
        {
            ownerIt->remove(key);
            if (ownerIt->isEmpty())
            {
                byOwner.erase(ownerIt);
            }
        }
    }
}

bool SuProblemManagerPrivate::sameRecord(const SuProblem& lhs, const SuProblem& rhs)
{
    return lhs.ownerId == rhs.ownerId && lhs.projectName == rhs.projectName && lhs.path == rhs.path &&
           lhs.line == rhs.line && lhs.column == rhs.column && lhs.endLine == rhs.endLine &&
           lhs.endColumn == rhs.endColumn && lhs.severity == rhs.severity && lhs.code == rhs.code &&
           lhs.message == rhs.message && lhs.source == rhs.source && lhs.category == rhs.category;
}

QT_END_NAMESPACE
