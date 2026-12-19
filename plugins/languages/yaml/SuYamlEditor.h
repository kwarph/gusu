// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

QT_BEGIN_NAMESPACE

class SuHighlighter;
class SuViewportHighlighter;

/**
 * @class SuYamlEditor
 * @brief The YAML editor: the shared text editor plus YAML syntax/folding.
 *
 * @details There is no YAML language service in this tree. The editor attaches only the
 * document syntax session (tree-sitter highlighting and folds) and follows the Editor theme
 * topic. YAML comments are `#` line comments; there is no block-comment syntax.
 */
class SuYamlEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuYamlEditor(QWidget* parent = nullptr);
    ~SuYamlEditor() override;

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
    void applyThemeToHighlighter();

    SuHighlighter* mHighlighter { nullptr };
    SuViewportHighlighter* mViewportHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
};

QT_END_NAMESPACE
