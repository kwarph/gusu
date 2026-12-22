// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QPalette>

QT_BEGIN_NAMESPACE

class QAction;
class QActionGroup;
class QSplitter;
class QTimer;
class QToolBar;
class QUrl;
class QWidget;
class SuFindBar;
class SuHighlighter;
class SuHtmlPreviewFind;
class SuHtmlView;

/**
 * @class SuHtmlEditor
 * @brief The HTML editor: the shared text editor, tree-sitter highlighting and a live preview.
 *
 * @details The view shows the HTML source in the shared text editor and a rendered preview
 * beside it. The top-right toolbar switches between editor-only, editor-and-preview and
 * preview-only modes (preview-only is the default). The preview follows the source after a
 * short debounce: SuHtmlView (litehtml + QPainter) renders the HTML/CSS with the file's
 * directory as the base URL for local links and images. The preview is static and read-only:
 * there is no JavaScript, form input or network resource loading. HTML has no line-comment
 * syntax; its block comment delimiters are `<!--` and `-->`. Script and style bodies are raw
 * text and are not highlighted as JavaScript or CSS. The editor has no HTML language service,
 * validation or Outline. Above the tree-sitter size cap the file opens as plain text and folding
 * uses the shared indentation fallback.
 */
class SuHtmlEditor : public SuTextEditor
{
    Q_OBJECT
public:
    enum class ViewMode
    {
        EditorOnly,
        EditorAndPreview,
        PreviewOnly
    };

    explicit SuHtmlEditor(QWidget* parent = nullptr);
    ~SuHtmlEditor() override;

    QToolBar* topRightToolBar() const override;

    ViewMode viewMode() const;
    void setViewMode(ViewMode mode);
    SuHtmlView* previewWidget() const;

    void saveExtraState(QVariantMap& state) const override;
    void restoreExtraState(const QVariantMap& state) override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void documentPathChanged(const QString& oldPath, const QString& newPath) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void retranslateUi() override;
    void showFind() override;
    void showReplace() override;
    void findNext() override;
    void findPrevious() override;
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
    void schedulePreview();
    void renderPreview();
    QUrl previewBaseUrl() const;
    QPalette previewPalette() const;
    void handlePreviewLink(const QUrl& url);
    bool usePreviewFind() const;

    SuHighlighter* mHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };

    QSplitter* mSplitter { nullptr };
    SuHtmlView* mPreview { nullptr };
    QWidget* mSourcePane { nullptr };
    QWidget* mPreviewPane { nullptr };
    SuFindBar* mPreviewFindBar { nullptr };
    SuHtmlPreviewFind* mPreviewFind { nullptr };
    QToolBar* mToolBar { nullptr };
    QAction* mEditorOnlyAction { nullptr };
    QAction* mSplitAction { nullptr };
    QAction* mPreviewOnlyAction { nullptr };
    QActionGroup* mModeGroup { nullptr };
    QTimer* mPreviewTimer { nullptr };
    ViewMode mMode { ViewMode::PreviewOnly };
};

QT_END_NAMESPACE
