// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPathGlob.h"

#include <QCoreApplication>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

bool SuPathGlob::compile(const QString& raw, SuPathGlob* out, QString* error)
{
    if (!out)
    {
        return false;
    }
    *out = SuPathGlob {};

    QString pattern = raw.trimmed();
    if (pattern.isEmpty())
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuPathGlob", "Invalid file pattern: %1").arg(raw);
        }
        return false;
    }

    SuPathGlob compiled;
    compiled.mSource = pattern;
    compiled.mDirectoryOnly = pattern.endsWith(QLatin1Char { '/' });
    if (compiled.mDirectoryOnly)
    {
        pattern.chop(1);
    }

    const bool anchored = pattern.startsWith(QLatin1Char { '/' });
    if (anchored)
    {
        pattern.remove(0, 1);
    }
    if (pattern.isEmpty())
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuPathGlob", "Invalid file pattern: %1").arg(raw);
        }
        return false;
    }

    compiled.mBasenameOnly = !anchored && !pattern.contains(QLatin1Char { '/' });

    QString expression;
    QString literal;
    const auto flushLiteral = [&]()
    {
        if (!literal.isEmpty())
        {
            expression += QRegularExpression::escape(literal);
            literal.clear();
        }
    };

    for (int index = 0; index < pattern.size(); ++index)
    {
        const QChar character = pattern.at(index);
        if (character == QLatin1Char { '*' })
        {
            flushLiteral();
            if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char { '*' })
            {
                ++index;
                if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char { '/' })
                {
                    // `**/` also matches zero directories, so `**/foo.cpp` finds root foo.cpp.
                    ++index;
                    expression += QStringLiteral("(?:.*/)?");
                }
                else
                {
                    expression += QStringLiteral(".*");
                }
            }
            else
            {
                expression += QStringLiteral("[^/]*");
            }
        }
        else if (character == QLatin1Char { '?' })
        {
            flushLiteral();
            expression += QStringLiteral("[^/]");
        }
        else
        {
            literal.append(character);
        }
    }
    flushLiteral();

    compiled.mExpression.setPattern(QStringLiteral("\\A") + expression + QStringLiteral("\\z"));
    if (!compiled.mExpression.isValid())
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuPathGlob", "Invalid file pattern: %1").arg(raw);
        }
        return false;
    }

    compiled.mCompiled = true;
    *out = compiled;
    return true;
}

bool SuPathGlob::isValid() const
{
    return mCompiled;
}

bool SuPathGlob::matches(const QString& relativePath, bool isDirectory) const
{
    if (!mCompiled || (mDirectoryOnly && !isDirectory))
    {
        return false;
    }

    const QString subject = mBasenameOnly ? QFileInfo { relativePath }.fileName() : relativePath;
    if (mExpression.match(subject).hasMatch())
    {
        return true;
    }

    // A directory pattern such as `build/**` has to prune the `build` directory itself, so
    // test the trailing slash form too.
    return isDirectory && !mBasenameOnly && mExpression.match(relativePath + QLatin1Char { '/' }).hasMatch();
}

QString SuPathGlob::source() const
{
    return mSource;
}

QT_END_NAMESPACE
