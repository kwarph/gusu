// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProblems.h"

#include <QObject>

QT_BEGIN_NAMESPACE

class SuProblemManagerPrivate;

class GUSU_EXPORT SuProblemManager : public QObject
{
    Q_OBJECT

public:
    explicit SuProblemManager(QObject* parent = nullptr);
    ~SuProblemManager() override;

    static SuProblemManager* instance();

    /// Monotonic revision of the last emitted change.
    quint64 revision() const;

    /// A consistent copy of every retained problem, in stable id order, with its revision.
    SuProblemsSnapshot snapshot() const;

    /// Replaces every problem owned by @p ownerId.
    void replaceProblems(const QString& ownerId, const QList<SuProblem>& problems);

    /// Adds or updates problems for @p ownerId without touching other owners.
    void addProblems(const QString& ownerId, const QList<SuProblem>& problems);

    /// Removes every problem owned by @p ownerId.
    void removeProblems(const QString& ownerId);

    /// Removes diagnostics produced by previous builds of @p projectName.
    void removeBuildProblems(const QString& projectName);

    void clearProject(const QString& projectName);
    void clearFile(const QString& path);
    void clearAll();

    QList<SuProblem> problemsForFile(const QString& path) const;
    QList<SuProblem> problemsForProject(const QString& projectName) const;
    int problemCount(const QString& projectName = {}) const;
    QPair<int, int> counts(const QString& projectName = {}) const;

signals:
    /**
     * @brief One transaction: added, updated and removed records with its revision.
     * @details Emitted only when the transaction actually changed the store, so a consumer
     * can apply changes blindly. A consumer that attaches later reads snapshot() first.
     */
    void changed(const SuProblemsChange& change);

private:
    void commit(SuProblemsChange& change);

private:
    SuProblemManagerPrivate* impl;
};

#ifndef problemManager
#define problemManager SuProblemManager::instance()
#endif

QT_END_NAMESPACE
