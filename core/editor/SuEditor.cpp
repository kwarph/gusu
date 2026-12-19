// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditor.h"

#include "SuTextViewer.h"

QT_BEGIN_NAMESPACE

SuEditor::SuEditor(QWidget* parent) :
    QcwView { parent }
{
}

SuEditor::~SuEditor() = default;

QHash<int, SuInlineAnnotation> SuEditor::inlineAnnotations(const QString& owner) const
{
    Q_UNUSED(owner)
    return {};
}

void SuEditor::focusEditor()
{
    setFocus(Qt::OtherFocusReason);
}

QT_END_NAMESPACE
