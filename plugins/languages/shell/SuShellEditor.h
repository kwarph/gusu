// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

QT_BEGIN_NAMESPACE

class SuHighlighter;

/**
 * @class SuShellEditor
 * @brief The shell editor: the shared text editor plus tree-sitter highlighting and folding.
 *
 * @details Shell comments are `#` line comments and there is no block-comment syntax. The editor
 * has no shell language service, execution or linting. Above the tree-sitter size cap it falls
 * back to the shared brace/comment folding and plain text.
 */
class SuShellEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuShellEditor(QWidget* parent = nullptr);
    ~SuShellEditor() override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void toggleLineComment() override;
    void toggleEndOfLineComment() override;
    bool supportsBlockComments() const override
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
