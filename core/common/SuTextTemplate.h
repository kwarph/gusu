// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QHash>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuTextTemplate
 * @brief Expands the `${placeholder}` references of a text template.
 *
 * @details The placeholder syntax is deliberately tiny: `${name}`, where `name` is one or more
 * letters, digits, `_` or `-`. A placeholder the caller did not supply is left exactly as it was
 * written, so a template can carry a value the current context has no answer for without the
 * expander silently writing an empty class name. The expander does not touch the text otherwise:
 * no escaping, no conditionals, no whitespace cleanup. A template that wraps its content in an
 * optional namespace therefore asks for two placeholders, one before and one after the content,
 * and accepts that an empty expansion leaves the line blank.
 *
 * @see SuCppTemplates
 */
class GUSU_EXPORT SuTextTemplate
{
public:
    SuTextTemplate() = delete;

    /**
     * @brief Replaces every `${key}` whose key appears in @p values.
     * @param text The template text.
     * @param values The values to substitute, keyed by placeholder name (no braces, no dollar).
     * @return The expanded text. Unknown placeholders are kept verbatim.
     */
    static QString expand(const QString& text, const QHash<QString, QString>& values);

    /**
     * @brief The placeholder names @p text uses, in order of first appearance.
     * @details Preferences pages use it to explain which values a template can reference.
     */
    static QStringList placeholders(const QString& text);
};

QT_END_NAMESPACE
