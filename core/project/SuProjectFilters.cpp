// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectFilters.h"

#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{

constexpr QLatin1String ClosedProjectsId { "closedProjects" };
constexpr QLatin1String DotFoldersId { "dotFolders" };
constexpr QLatin1String DotFilesId { "dotFiles" };
constexpr QLatin1String BuildOutputId { "buildOutput" };
constexpr QLatin1String CompiledArtifactsId { "compiledArtifacts" };
constexpr QLatin1String PythonCachesId { "pythonCaches" };

/// Case-insensitive whole-name wildcard match (`*` any sequence, `?` one character); the
/// generic fallback when a pattern cannot be reduced to a prefix/suffix/contains test.
bool wildcardMatches(const QString& wildcard, const QString& name)
{
    int patternIndex = 0;
    int nameIndex = 0;
    int starIndex = -1;
    int matchIndex = 0;
    while (nameIndex < name.size())
    {
        if (patternIndex == wildcard.size())
        {
            // The remaining name is consumed by the last '*' when there is one.
            return starIndex >= 0;
        }
        if (patternIndex < wildcard.size())
        {
            const QChar patternCharacter = wildcard.at(patternIndex);
            if (patternCharacter == QLatin1Char { '*' })
            {
                starIndex = patternIndex++;
                matchIndex = nameIndex;
                continue;
            }
            if (patternCharacter == QLatin1Char { '?' } ||
                patternCharacter.toCaseFolded() == name.at(nameIndex).toCaseFolded())
            {
                ++patternIndex;
                ++nameIndex;
                continue;
            }
        }
        if (starIndex >= 0)
        {
            patternIndex = starIndex + 1;
            nameIndex = ++matchIndex;
            continue;
        }
        return false;
    }
    while (patternIndex < wildcard.size() && wildcard.at(patternIndex) == QLatin1Char { '*' })
    {
        ++patternIndex;
    }
    return patternIndex == wildcard.size();
}

} // namespace

SuProjectFilterState::SuProjectFilterState(QObject* parent) :
    QObject { parent }
{
    for (const SuProjectFilterItem& item : items())
    {
        mEnabled.insert(QString { item.id }, item.defaultEnabled);
    }
    compile();
}

QList<SuProjectFilterItem> SuProjectFilterState::items()
{
    return { { ClosedProjectsId,
               tr("Closed projects"),
               tr("Hide projects that are closed in this workspace. Uncheck to show them and reopen them."),
               {},
               SuProjectFilterTarget::ClosedProjects,
               false },
             { DotFoldersId,
               tr("Dot folders"),
               tr("Folders whose names start with a dot, such as .git, .gusu, .cache and .idea."),
               { QStringLiteral(".*") },
               SuProjectFilterTarget::Folders,
               false },
             { DotFilesId,
               tr("Dot files"),
               tr("Files whose names start with a dot, such as .gitignore and .clang-format."),
               { QStringLiteral(".*") },
               SuProjectFilterTarget::Files,
               false },
             { BuildOutputId,
               tr("Build output"),
               tr("Build directories directly under the project root, such as build, target, build-release, <br/>"
                  "Debug, Release and out. Source folders with the same name deeper in the tree "
                  "(for example core/build) stay visible."),
               { QStringLiteral("build"), QStringLiteral("target"), QStringLiteral("build-*"), QStringLiteral("_build"),
                 QStringLiteral("out"), QStringLiteral("cmake-build-*"), QStringLiteral("CMakeFiles"),
                 QStringLiteral("CMakeCache.txt"), QStringLiteral("cmake_install.cmake"), QStringLiteral("Debug"),
                 QStringLiteral("Release"), QStringLiteral("RelWithDebInfo"), QStringLiteral("MinSizeRel") },
               SuProjectFilterTarget::Both,
               false },
             { CompiledArtifactsId,
               tr("Compiled objects and binaries"),
               tr("Object files, libraries and executables, such as *.o, *.a, *.so and *.exe."),
               { QStringLiteral("*.o"), QStringLiteral("*.obj"), QStringLiteral("*.a"), QStringLiteral("*.lib"),
                 QStringLiteral("*.so"), QStringLiteral("*.so.*"), QStringLiteral("*.dylib"), QStringLiteral("*.dll"),
                 QStringLiteral("*.exe"), QStringLiteral("*.pdb"), QStringLiteral("*.ilk"), QStringLiteral("*.gch"),
                 QStringLiteral("*.pch") },
               SuProjectFilterTarget::Files,
               false },
             { PythonCachesId,
               tr("Python caches and environments"),
               tr("Python bytecode caches and virtual environments, such as __pycache__, *.pyc, "
                  ".venv and .pytest_cache."),
               { QStringLiteral("__pycache__"), QStringLiteral("*.pyc"), QStringLiteral("*.pyo"),
                 QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral(".mypy_cache"),
                 QStringLiteral(".ruff_cache"), QStringLiteral(".pytest_cache") },
               SuProjectFilterTarget::Both,
               false } };
}

bool SuProjectFilterState::isEnabled(const QString& id) const
{
    for (const SuProjectFilterItem& item : items())
    {
        if (QString { item.id } == id)
        {
            return mEnabled.value(id, item.defaultEnabled);
        }
    }

    return false;
}

QHash<QString, bool> SuProjectFilterState::enabledItems() const
{
    QHash<QString, bool> enabled;
    for (const SuProjectFilterItem& item : items())
    {
        const QString id = QString { item.id };
        enabled.insert(id, isEnabled(id));
    }
    return enabled;
}

QStringList SuProjectFilterState::customPatterns() const
{
    return mCustomPatterns;
}

bool SuProjectFilterState::hidesClosedProjects() const
{
    return mHideClosedProjects;
}

bool SuProjectFilterState::matchesName(const QString& name, bool isFile) const
{
    // A bare name is always a top-level entry, which keeps the historical helper useful to
    // callers that only have a name.
    return matchesPath(name, name, isFile);
}

bool SuProjectFilterState::matchesPath(const QString& relativePath, const QString& name, bool isFile) const
{
    if (name.isEmpty())
    {
        return false;
    }

    const bool topLevel = !relativePath.contains(QLatin1Char('/'));

    for (const CompiledPattern& pattern : mPatterns)
    {
        if (pattern.target == SuProjectFilterTarget::Files && !isFile)
        {
            continue;
        }
        if (pattern.target == SuProjectFilterTarget::Folders && isFile)
        {
            continue;
        }
        if (pattern.topLevelOnly && !topLevel)
        {
            continue;
        }

        if (matchesPattern(pattern, name))
        {
            return true;
        }
    }

    return false;
}

void SuProjectFilterState::apply(const QHash<QString, bool>& enabled, const QStringList& customPatterns)
{
    QHash<QString, bool> nextEnabled;
    for (const SuProjectFilterItem& item : items())
    {
        const QString id = QString { item.id };
        nextEnabled.insert(id, enabled.value(id, item.defaultEnabled));
    }

    const QStringList nextCustomPatterns = normalizedPatterns(customPatterns);
    if (nextEnabled == mEnabled && nextCustomPatterns == mCustomPatterns)
    {
        return;
    }

    emit aboutToChange();

    mEnabled = nextEnabled;
    mCustomPatterns = nextCustomPatterns;
    compile();

    emit changed();
}

void SuProjectFilterState::compile()
{
    mPatterns.clear();
    mHideClosedProjects = false;

    const auto appendPattern = [this](const QString& wildcard, SuProjectFilterTarget target, bool topLevelOnly = false)
    {
        if (!wildcard.isEmpty())
        {
            CompiledPattern compiled = compilePattern(wildcard);
            compiled.target = target;
            compiled.topLevelOnly = topLevelOnly;
            mPatterns.append(compiled);
        }
    };

    for (const SuProjectFilterItem& item : items())
    {
        if (!isEnabled(QString { item.id }))
        {
            continue;
        }

        if (item.target == SuProjectFilterTarget::ClosedProjects)
        {
            mHideClosedProjects = true;
            continue;
        }

        // The Build output category describes the project's own build tree, not every folder
        // that happens to be called "build": only entries directly under the project root match.
        const bool topLevelOnly = item.id == BuildOutputId;
        for (const QString& pattern : item.patterns)
        {
            appendPattern(pattern, item.target, topLevelOnly);
        }
    }

    for (const QString& customPattern : mCustomPatterns)
    {
        QString pattern = customPattern;
        SuProjectFilterTarget target = SuProjectFilterTarget::Both;
        if (pattern.endsWith(QLatin1Char('/')))
        {
            pattern.chop(1);
            target = SuProjectFilterTarget::Folders;
        }

        if (!pattern.isEmpty())
        {
            appendPattern(pattern, target);
        }
    }
}

SuProjectFilterState::CompiledPattern SuProjectFilterState::compilePattern(const QString& wildcard)
{
    CompiledPattern compiled;
    compiled.wildcard = wildcard;

    const bool hasQuestion = wildcard.contains(QLatin1Char { '?' });
    const int firstStar = wildcard.indexOf(QLatin1Char { '*' });
    const int lastStar = wildcard.lastIndexOf(QLatin1Char { '*' });
    if (!hasQuestion && firstStar < 0)
    {
        compiled.kind = CompiledPattern::Kind::Exact;
        compiled.prefix = wildcard;
    }
    else if (!hasQuestion && firstStar == lastStar)
    {
        if (firstStar == 0)
        {
            compiled.kind = CompiledPattern::Kind::Suffix;
            compiled.suffix = wildcard.mid(1);
        }
        else if (firstStar == wildcard.size() - 1)
        {
            compiled.kind = CompiledPattern::Kind::Prefix;
            compiled.prefix = wildcard.left(firstStar);
        }
        else
        {
            compiled.kind = CompiledPattern::Kind::PrefixSuffix;
            compiled.prefix = wildcard.left(firstStar);
            compiled.suffix = wildcard.mid(firstStar + 1);
        }
    }
    else if (!hasQuestion && firstStar == 0 && lastStar == wildcard.size() - 1 &&
             wildcard.indexOf(QLatin1Char { '*' }, 1) == lastStar)
    {
        compiled.kind = CompiledPattern::Kind::Contains;
        compiled.prefix = wildcard.mid(1, wildcard.size() - 2);
    }
    return compiled;
}

bool SuProjectFilterState::matchesPattern(const CompiledPattern& pattern, const QString& name)
{
    switch (pattern.kind)
    {
    case CompiledPattern::Kind::Exact:
        return name.compare(pattern.prefix, Qt::CaseInsensitive) == 0;
    case CompiledPattern::Kind::Prefix:
        return name.startsWith(pattern.prefix, Qt::CaseInsensitive);
    case CompiledPattern::Kind::Suffix:
        return name.endsWith(pattern.suffix, Qt::CaseInsensitive);
    case CompiledPattern::Kind::Contains:
        return name.contains(pattern.prefix, Qt::CaseInsensitive);
    case CompiledPattern::Kind::PrefixSuffix:
        return name.size() >= pattern.prefix.size() + pattern.suffix.size() &&
               name.startsWith(pattern.prefix, Qt::CaseInsensitive) &&
               name.endsWith(pattern.suffix, Qt::CaseInsensitive);
    case CompiledPattern::Kind::Wildcard:
        break;
    }
    return wildcardMatches(pattern.wildcard, name);
}

QStringList SuProjectFilterState::normalizedPatterns(const QStringList& patterns)
{
    QStringList normalized;
    QSet<QString> seen;
    for (const QString& rawPattern : patterns)
    {
        const QString pattern = rawPattern.trimmed();
        if (pattern.isEmpty())
        {
            continue;
        }

        const QString key = pattern.toCaseFolded();
        if (seen.contains(key))
        {
            continue;
        }

        seen.insert(key);
        normalized.append(pattern);
    }

    return normalized;
}

QT_END_NAMESPACE
