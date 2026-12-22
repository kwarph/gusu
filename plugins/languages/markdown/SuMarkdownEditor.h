// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuMarkdownRenderer.h"
#include "SuTextEditor.h"

#include <QPalette>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QAction;
class QActionGroup;
class QSplitter;
class QTimer;
class QToolBar;
class QUrl;
class QWidget;
class SuFindBar;
class SuMarkdownHighlighter;
class SuMarkdownPreviewFind;
class SuHtmlView;
class SuMarkdownOutlineProxyModel;
class SuOutlineProxyModel;

/**
 * @class SuMarkdownEditor
 * @brief The CLion-style Markdown editor: source, live preview and a heading Outline.
 *
 * @details The view shows the Markdown source in the shared text editor and a rendered preview
 * beside it. The top-right toolbar switches between editor-only, editor-and-preview and
 * preview-only modes (preview-only is the default). The preview follows the source after
 * a short debounce: md4c renders the Markdown to HTML and SuHtmlView (litehtml + QPainter) lays it
 * out with the GitHub-like preview stylesheet. The Outline lists the ATX/setext headings and
 * follows the caret inside its section. There is no Markdown language service.
 */
class SuMarkdownEditor : public SuTextEditor
{
    Q_OBJECT
    friend class SuMarkdownOutlineProxyModel;

public:
    enum class ViewMode
    {
        EditorOnly,
        EditorAndPreview,
        PreviewOnly
    };

    explicit SuMarkdownEditor(QWidget* parent = nullptr);
    ~SuMarkdownEditor() override;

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
    SuOutlineProxyModel* createOutlineModel() override;
    void changeEvent(QEvent* event) override;
    void retranslateUi() override;
    void showFind() override;
    void showReplace() override;
    void findNext() override;
    void findPrevious() override;
    void revealPosition(int position, bool center = false) override;
    void revealRange(int start, int end) override;
    bool supportsLineComments() const override
    {
        return false;
    }
    bool supportsBlockComments() const override
    {
        return false;
    }
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::None;
    }

private:
    void reloadTheme();
    void renderPreview();
    void schedulePreview();
    QUrl previewBaseUrl() const;
    QPalette previewPalette() const;
    QString previewStyleSheet() const;
    void handlePreviewLink(const QUrl& url);
    void showPreviewImage(const QUrl& url);
    void syncPreviewToSourcePosition(int position);
    const SuMarkdownRenderer::Result& parsedMarkdown();
    bool usePreviewFind() const;

    SuMarkdownHighlighter* mHighlighter { nullptr };
    SuEditorTheme mTheme;
    QSplitter* mSplitter { nullptr };
    SuHtmlView* mPreview { nullptr };
    QWidget* mSourcePane { nullptr };
    QWidget* mPreviewPane { nullptr };
    SuFindBar* mPreviewFindBar { nullptr };
    SuMarkdownPreviewFind* mPreviewFind { nullptr };
    QStringList mPreviewCodeBlocks;
    QList<SuMarkdownRenderer::Heading> mPreviewHeadings;
    QString mPreviewText;
    QString mParsedText;
    SuMarkdownRenderer::Result mParsedResult;
    bool mParsedResultValid { false };
    int mPendingPreviewSyncPosition { -1 };
    QToolBar* mToolBar { nullptr };
    QAction* mEditorOnlyAction { nullptr };
    QAction* mSplitAction { nullptr };
    QAction* mPreviewOnlyAction { nullptr };
    QActionGroup* mModeGroup { nullptr };
    QTimer* mPreviewTimer { nullptr };
    QTimer* mOutlineTimer { nullptr };
    SuMarkdownOutlineProxyModel* mOutlineProxy { nullptr };
    ViewMode mMode { ViewMode::PreviewOnly };
};

QT_END_NAMESPACE
