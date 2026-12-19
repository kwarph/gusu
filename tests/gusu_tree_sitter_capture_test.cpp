// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The capture-name vocabulary: dotted tree-sitter names resolve to roles, and the shipped C++
// query has no capture the mapping silently drops.

#include "SuTreeSitterLanguage.h"

#include <QCoreApplication>
#include <QFile>
#include <QSet>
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

QSet<QString> capturesIn(const QByteArray& query)
{
    QSet<QString> captures;
    const QString text = QString::fromUtf8(query);
    for (int index = 0; index < text.size(); ++index)
    {
        if (text.at(index) != QLatin1Char('@'))
        {
            continue;
        }
        int end = index + 1;
        while (end < text.size())
        {
            const QChar character = text.at(end);
            if (!character.isLetterOrNumber() && character != QLatin1Char('_') && character != QLatin1Char('.'))
            {
                break;
            }
            ++end;
        }
        if (end > index + 1)
        {
            captures.insert(text.mid(index + 1, end - index - 1));
        }
    }
    return captures;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-tree-sitter-capture-test"));

    check(suTreeSitterCaptureRole(QStringLiteral("namespace")) == SuHighlightRole::Namespace,
          QStringLiteral("the namespace capture has a role"));
    check(suTreeSitterCaptureRole(QStringLiteral("variable.parameter")) == SuHighlightRole::Variable,
          QStringLiteral("a dotted variable capture falls back to its prefix"));
    check(suTreeSitterCaptureRole(QStringLiteral("type.builtin")) == SuHighlightRole::Type,
          QStringLiteral("a dotted type capture falls back to its prefix"));
    check(suTreeSitterCaptureRole(QStringLiteral("preproc")) == SuHighlightRole::Preprocessor,
          QStringLiteral("the standard preproc capture has a role"));
    check(suTreeSitterCaptureRole(QStringLiteral("comment.documentation")) == SuHighlightRole::Comment,
          QStringLiteral("a dotted comment capture falls back to its prefix"));
    check(suTreeSitterCaptureRole(QStringLiteral("punctuation")) == SuHighlightRole::Normal,
          QStringLiteral("an unknown capture stays normal"));

    const QHash<QString, SuHighlightRole> overrides { { QStringLiteral("type.builtin"), SuHighlightRole::Builtin } };
    check(suTreeSitterCaptureRole(QStringLiteral("type.builtin"), overrides) == SuHighlightRole::Builtin,
          QStringLiteral("a language override wins over the default prefix"));
    check(suTreeSitterCaptureRole(QStringLiteral("type"), overrides) == SuHighlightRole::Type,
          QStringLiteral("an override for a leaf does not change its parent"));

    QFile queryFile { QStringLiteral(GUSU_CPP_HIGHLIGHTS) };
    const bool queryLoaded = queryFile.open(QIODevice::ReadOnly);
    check(queryLoaded, QStringLiteral("the curated C++ query loads"));
    if (!queryLoaded)
    {
        return 1;
    }

    const QSet<QString> captures = capturesIn(queryFile.readAll());
    check(!captures.isEmpty(), QStringLiteral("the curated query has captures"));
    for (const QString& capture : captures)
    {
        check(suTreeSitterCaptureRole(capture) != SuHighlightRole::Normal,
              QStringLiteral("the shipped query capture '%1' maps to a role").arg(capture));
    }

    return failures == 0 ? 0 : 1;
}
