// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuGitStatusParser.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{

SuVcsChangeKind kindFor(QChar code)
{
    if (code == QLatin1Char('.'))
    {
        return SuVcsChangeKind::Untouched;
    }
    if (code == QLatin1Char('M'))
    {
        return SuVcsChangeKind::Modified;
    }
    if (code == QLatin1Char('T'))
    {
        return SuVcsChangeKind::TypeChanged;
    }
    if (code == QLatin1Char('A'))
    {
        return SuVcsChangeKind::Added;
    }
    if (code == QLatin1Char('D'))
    {
        return SuVcsChangeKind::Deleted;
    }
    if (code == QLatin1Char('R'))
    {
        return SuVcsChangeKind::Renamed;
    }
    if (code == QLatin1Char('C'))
    {
        return SuVcsChangeKind::Copied;
    }
    if (code == QLatin1Char('U'))
    {
        return SuVcsChangeKind::Unmerged;
    }
    if (code == QLatin1Char('?'))
    {
        return SuVcsChangeKind::Untracked;
    }

    return SuVcsChangeKind::Untouched;
}

int parseCount(const QString& token)
{
    QString value = token;
    if (value.startsWith(QLatin1Char('+')) || value.startsWith(QLatin1Char('-')))
    {
        value.remove(0, 1);
    }

    bool ok = false;
    const int parsed = value.toInt(&ok);
    return ok ? parsed : 0;
}

QString pathFromFields(const QStringList& fields, int firstField)
{
    return fields.mid(firstField).join(QLatin1Char(' '));
}

} // namespace

SuVcsRepositoryStatus SuGitStatusParser::parse(const QByteArray& output, const QString& root)
{
    return parse(output, root, Limits {});
}

SuVcsRepositoryStatus SuGitStatusParser::parse(const QByteArray& output, const QString& root, const Limits& limits)
{
    SuVcsRepositoryStatus status;

    const QString trimmedRoot = root.trimmed();
    if (!trimmedRoot.isEmpty())
    {
        status.root = QDir::cleanPath(QFileInfo { trimmedRoot }.absoluteFilePath());
        status.name = QFileInfo { status.root }.fileName();
        if (status.name.isEmpty())
        {
            status.name = status.root;
        }
    }

    QByteArray data = output;
    if (limits.maxBytes > 0 && data.size() > limits.maxBytes)
    {
        data.truncate(limits.maxBytes);
        status.truncated = true;
    }

    // A `-z` record always ends with NUL. If the process output was cut in the middle of a
    // record, keep only the complete prefix and report the truncation.
    if (!data.isEmpty() && !data.endsWith('\0'))
    {
        const qsizetype lastNul = data.lastIndexOf('\0');
        if (lastNul < 0)
        {
            data.clear();
        }
        else
        {
            data.truncate(lastNul + 1);
        }
        status.truncated = true;
    }

    const QList<QByteArray> records = data.split('\0');
    for (qsizetype index = 0; index < records.size(); ++index)
    {
        const QByteArray& record = records.at(index);
        if (record.isEmpty())
        {
            continue;
        }

        if (record.startsWith('#'))
        {
            const QString header = QString::fromUtf8(record);
            const QStringList fields = header.split(QLatin1Char(' '), Qt::KeepEmptyParts);
            if (fields.size() < 3)
            {
                continue;
            }

            const QString key = fields.at(1);
            const QString value = fields.mid(2).join(QLatin1Char(' '));
            if (key == QLatin1String("branch.oid"))
            {
                if (value == QLatin1String("(initial)"))
                {
                    status.unborn = true;
                    status.head.clear();
                }
                else
                {
                    status.head = value;
                }
            }
            else if (key == QLatin1String("branch.head"))
            {
                if (value == QLatin1String("(detached)"))
                {
                    status.detached = true;
                    status.branch.clear();
                }
                else
                {
                    status.branch = value;
                }
            }
            else if (key == QLatin1String("branch.upstream"))
            {
                status.upstream = value;
            }
            else if (key == QLatin1String("branch.ab") && fields.size() >= 4)
            {
                status.ahead = parseCount(fields.at(2));
                status.behind = qAbs(parseCount(fields.at(3)));
            }
            continue;
        }

        const char type = record.at(0);
        if (type == '!')
        {
            continue;
        }
        if (type != '1' && type != '2' && type != 'u' && type != '?')
        {
            continue;
        }

        const QString text = QString::fromUtf8(record);
        const QStringList fields = text.split(QLatin1Char(' '), Qt::KeepEmptyParts);
        if (fields.size() < 2)
        {
            continue;
        }

        SuVcsFileStatus file;
        if (type == '?')
        {
            file.path = pathFromFields(fields, 1);
            file.directory = file.path.endsWith(QLatin1Char('/'));
            while (file.path.endsWith(QLatin1Char('/')))
            {
                file.path.chop(1);
            }
            file.unstaged = SuVcsChangeKind::Untracked;
        }
        else
        {
            if (fields.size() < 3)
            {
                continue;
            }

            const QString xy = fields.at(1);
            if (xy.size() < 2)
            {
                continue;
            }

            file.submodule = fields.at(2).startsWith(QLatin1Char('S'));
            if (type == 'u')
            {
                if (fields.size() < 11)
                {
                    continue;
                }
                file.path = pathFromFields(fields, 10);
                file.conflict = true;
                file.staged = SuVcsChangeKind::Unmerged;
                file.unstaged = SuVcsChangeKind::Unmerged;
            }
            else if (type == '2')
            {
                if (fields.size() < 10)
                {
                    continue;
                }
                file.path = pathFromFields(fields, 9);
                file.staged = kindFor(xy.at(0));
                file.unstaged = kindFor(xy.at(1));

                // In `-z` mode a rename/copy record is followed by one extra NUL field with
                // the original path. Consume it even when it looks like another record.
                ++index;
                if (index >= records.size())
                {
                    continue;
                }
                file.originalPath = QString::fromUtf8(records.at(index));
            }
            else
            {
                if (fields.size() < 9)
                {
                    continue;
                }
                file.path = pathFromFields(fields, 8);
                file.staged = kindFor(xy.at(0));
                file.unstaged = kindFor(xy.at(1));
            }
        }

        if (file.path.isEmpty())
        {
            continue;
        }
        if (file.staged == SuVcsChangeKind::Untouched && file.unstaged == SuVcsChangeKind::Untouched)
        {
            continue;
        }
        if (limits.maxRecords > 0 && status.files.size() >= limits.maxRecords)
        {
            status.truncated = true;
            break;
        }

        status.files.append(file);
    }

    return status;
}

QT_END_NAMESPACE
