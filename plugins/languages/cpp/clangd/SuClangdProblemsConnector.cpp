// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdProblemsConnector.h"

#include "SuLanguageService.h"
#include "SuLspProblems.h"
#include "SuProblemManager.h"
#include "SuProject.h"
#include "SuProjectManager.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
bool isUnder(const QString& path, const QString& directory)
{
    if (path.isEmpty() || directory.isEmpty())
    {
        return false;
    }

    if (path == directory)
    {
        return true;
    }

    if (directory == QStringLiteral("/"))
    {
        return path.startsWith(QLatin1Char { '/' });
    }

    return path.startsWith(directory + QLatin1Char { '/' });
}
} // namespace

SuClangdProblemsConnector::SuClangdProblemsConnector(SuLanguageService* service, QObject* parent) :
    QObject { parent }, mService { service }
{
    if (!mService)
    {
        return;
    }

    QObject::connect(mService, &SuLanguageService::diagnosticsPublished, this,
                     [this](const QString& path, const QList<SuDiagnostic>& diagnostics, int)
    {
        publish(path, diagnostics);
    });
}

void SuClangdProblemsConnector::publish(const QString& path, const QList<SuDiagnostic>& diagnostics)
{
    if (path.isEmpty())
    {
        return;
    }

    const QString ownerId = QStringLiteral("clangd/%1").arg(path);
    const QString projectName = projectNameForPath(path);

    QList<SuProblem> problems;
    problems.reserve(diagnostics.size());
    for (const SuDiagnostic& diagnostic : diagnostics)
    {
        problems.append(
            SuLspProblems::fromDiagnostic(path, diagnostic, ownerId, QStringLiteral("clangd"), projectName));
    }

    // replaceProblems with an empty list removes the document's records; the store suppresses
    // the no-op when nothing was there.
    problemManager->replaceProblems(ownerId, problems);
}

QString SuClangdProblemsConnector::projectNameForPath(const QString& path) const
{
    if (!projectManager->isInitialized())
    {
        return {};
    }

    const QString absolute = QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
    QString name;
    int longest = -1;
    const auto projects = projectManager->allProjects();
    for (auto it = projects.cbegin(); it != projects.cend(); ++it)
    {
        SuProject* project = it.value();
        if (!project)
        {
            continue;
        }

        const QString location = QDir::cleanPath(QFileInfo { project->location() }.absoluteFilePath());
        if (!isUnder(absolute, location))
        {
            continue;
        }

        if (location.size() > longest)
        {
            longest = location.size();
            name = it.key();
        }
    }

    return name;
}

QT_END_NAMESPACE
