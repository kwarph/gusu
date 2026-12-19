// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTextTemplate.h"

#include <QRegularExpression>

QT_BEGIN_NAMESPACE

namespace
{
const QRegularExpression& placeholderPattern()
{
    static const QRegularExpression pattern { QStringLiteral("\\$\\{([A-Za-z0-9_-]+)\\}") };
    return pattern;
}
} // namespace

QString SuTextTemplate::expand(const QString& text, const QHash<QString, QString>& values)
{
    QString expanded;
    expanded.reserve(text.size());

    const auto& pattern = placeholderPattern();
    int last = 0;
    auto match = pattern.globalMatch(text);
    while (match.hasNext())
    {
        const auto placeholder = match.next();
        const QString key = placeholder.captured(1);
        const auto value = values.constFind(key);
        if (value == values.cend())
        {
            // Keep writing the template's own text; the unknown placeholder stays as typed.
            continue;
        }

        expanded += text.mid(last, placeholder.capturedStart() - last);
        expanded += value.value();
        last = placeholder.capturedEnd();
    }

    expanded += text.mid(last);
    return expanded;
}

QStringList SuTextTemplate::placeholders(const QString& text)
{
    QStringList names;
    const auto& pattern = placeholderPattern();
    auto match = pattern.globalMatch(text);
    while (match.hasNext())
    {
        const QString name = match.next().captured(1);
        if (!names.contains(name))
        {
            names.append(name);
        }
    }
    return names;
}

QT_END_NAMESPACE
