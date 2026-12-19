// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

QT_BEGIN_NAMESPACE

class SuHighlighter;

/**
 * @class SuCssEditor
 * @brief The CSS editor: the shared text editor plus tree-sitter highlighting and folding.
 *
 * @details CSS has `/* ... *\/` block comments and no line-comment syntax. The editor has no CSS
 * language service, validation or formatting. Above the tree-sitter size cap it falls back to
 * the shared brace folding and plain text.
 */
class SuCssEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuCssEditor(QWidget* parent = nullptr);
    ~SuCssEditor() override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool supportsLineComments() const override
    {
        return false;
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
