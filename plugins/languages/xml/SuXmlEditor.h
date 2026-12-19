// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

QT_BEGIN_NAMESPACE

class SuHighlighter;

/**
 * @class SuXmlEditor
 * @brief The XML editor: the shared text editor plus tree-sitter highlighting and folding.
 *
 * @details XML has no line-comment syntax; its block comment delimiters are `<!--` and `-->`.
 * The editor has no XML language service, validation or formatting. Above the tree-sitter
 * size cap the document stays plain text and folding uses the shared indentation fallback.
 */
class SuXmlEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuXmlEditor(QWidget* parent = nullptr);
    ~SuXmlEditor() override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool supportsLineComments() const override
    {
        return false;
    }
    QString blockCommentStart() const override
    {
        return QStringLiteral("<!--");
    }
    QString blockCommentEnd() const override
    {
        return QStringLiteral("-->");
    }
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::None;
    }

private:
    void installSyntaxForDocument();
    void installHighlighter();
    void reloadTheme();

    SuHighlighter* mHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
};

QT_END_NAMESPACE
