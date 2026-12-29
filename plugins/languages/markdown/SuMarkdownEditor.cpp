// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownEditor.h"

#include "SuMarkdownHighlighter.h"
#include "SuMarkdownPreviewFind.h"
#include "SuMarkdownImageViewer.h"
#include "SuMarkdownRenderer.h"
#include "SuMarkdownPreviewStyle.h"
#include "SuMarkdownOutlineModel.h"
#include "SuMarkdownOutlineProxyModel.h"
#include "SuHtmlView.h"

#include "SuEditorService.h"
#include "SuEditorThemeManager.h"
#include "SuFindBar.h"
#include "SuServices.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuTextViewer.h"
#include "SuToolBar.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QPalette>
#include <QScrollBar>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuMarkdownEditor::SuMarkdownEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());
    mHighlighter = new SuMarkdownHighlighter { document() };
    mHighlighter->setThemeWithoutRehighlight(mTheme);

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }

    // Replace the base layout's viewer slot with a horizontal splitter so the source and the
    // preview share the editor area. The find bar above and the Vim line below stay where the
    // base editor put them.
    auto* editorLayout = qobject_cast<QVBoxLayout*>(layout());
    if (editorLayout && textViewer())
    {
        QWidget* viewerWidget = textViewer();
        SuFindBar* editorFindBar = findBar();
        const int viewerIndex = editorLayout->indexOf(viewerWidget);
        const int findIndex = editorFindBar ? editorLayout->indexOf(editorFindBar) : -1;
        const int splitterIndex = findIndex >= 0 ? findIndex : qMax(0, viewerIndex);
        if (viewerIndex >= 0)
        {
            editorLayout->removeWidget(viewerWidget);
        }
        if (editorFindBar && findIndex >= 0)
        {
            editorLayout->removeWidget(editorFindBar);
        }

        mSplitter = new QSplitter { Qt::Horizontal, this };
        mSplitter->setObjectName(QStringLiteral("markdownSplitter"));
        mSplitter->setChildrenCollapsible(false);

        mSourcePane = new QWidget { mSplitter };
        mSourcePane->setObjectName(QStringLiteral("markdownSourcePane"));
        auto* sourceLayout = new QVBoxLayout { mSourcePane };
        sourceLayout->setContentsMargins(0, 0, 0, 0);
        sourceLayout->setSpacing(0);
        if (editorFindBar)
        {
            editorFindBar->setObjectName(QStringLiteral("markdownEditorFindBar"));
            sourceLayout->addWidget(editorFindBar);
        }
        sourceLayout->addWidget(viewerWidget, 1);
        mSplitter->addWidget(mSourcePane);

        mPreviewPane = new QWidget { mSplitter };
        mPreviewPane->setObjectName(QStringLiteral("markdownPreviewPane"));
        auto* previewLayout = new QVBoxLayout { mPreviewPane };
        previewLayout->setContentsMargins(0, 0, 0, 0);
        previewLayout->setSpacing(0);
        mPreviewFindBar = new SuFindBar { mPreviewPane };
        mPreviewFindBar->setObjectName(QStringLiteral("markdownPreviewFindBar"));
        mPreviewFindBar->hide();
        previewLayout->addWidget(mPreviewFindBar);

        mPreview = new SuHtmlView { mPreviewPane };
        mPreview->setObjectName(QStringLiteral("markdownPreview"));
        previewLayout->addWidget(mPreview, 1);
        mPreviewFind = new SuMarkdownPreviewFind { mPreview, mPreviewFindBar, this };
        connect(mPreview, &SuHtmlView::linkClicked, this, &SuMarkdownEditor::handlePreviewLink);
        connect(mPreview, &SuHtmlView::imageClicked, this, &SuMarkdownEditor::showPreviewImage);
        connect(mPreview, &SuHtmlView::findRequested, this, [this]()
        {
            if (mPreviewFind)
            {
                mPreviewFind->showFind();
            }
        });
        mSplitter->addWidget(mPreviewPane);
        mSplitter->setStretchFactor(0, 1);
        mSplitter->setStretchFactor(1, 1);

        editorLayout->insertWidget(qBound(0, splitterIndex, editorLayout->count()), mSplitter, 1);
    }

    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("markdownToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mModeGroup = new QActionGroup { this };
    mModeGroup->setExclusive(true);

    mEditorOnlyAction = new QAction { tr("Editor Only"), this };
    mEditorOnlyAction->setObjectName(QStringLiteral("markdownModeEditor"));
    mEditorOnlyAction->setCheckable(true);
    mEditorOnlyAction->setIcon(SuIcons::icon(SuIconNames::MarkdownEditor));
    mEditorOnlyAction->setToolTip(tr("Show only the Markdown source"));
    mModeGroup->addAction(mEditorOnlyAction);

    mSplitAction = new QAction { tr("Editor and Preview"), this };
    mSplitAction->setObjectName(QStringLiteral("markdownModeSplit"));
    mSplitAction->setCheckable(true);
    mSplitAction->setIcon(SuIcons::icon(SuIconNames::MarkdownSplit));
    mSplitAction->setToolTip(tr("Show the source and the preview side by side"));
    mModeGroup->addAction(mSplitAction);

    mPreviewOnlyAction = new QAction { tr("Preview Only"), this };
    mPreviewOnlyAction->setObjectName(QStringLiteral("markdownModePreview"));
    mPreviewOnlyAction->setCheckable(true);
    mPreviewOnlyAction->setIcon(SuIcons::icon(SuIconNames::MarkdownPreview));
    mPreviewOnlyAction->setToolTip(tr("Show only the rendered preview"));
    mModeGroup->addAction(mPreviewOnlyAction);

    mToolBar->addAction(mEditorOnlyAction);
    mToolBar->addAction(mSplitAction);
    mToolBar->addAction(mPreviewOnlyAction);

    connect(mEditorOnlyAction, &QAction::triggered, this, [this]()
    {
        setViewMode(ViewMode::EditorOnly);
    });
    connect(mSplitAction, &QAction::triggered, this, [this]()
    {
        setViewMode(ViewMode::EditorAndPreview);
    });
    connect(mPreviewOnlyAction, &QAction::triggered, this, [this]()
    {
        setViewMode(ViewMode::PreviewOnly);
    });

    mPreviewTimer = new QTimer { this };
    mPreviewTimer->setSingleShot(true);
    mPreviewTimer->setInterval(150);
    connect(mPreviewTimer, &QTimer::timeout, this, [this]()
    {
        renderPreview();
    });

    mOutlineTimer = new QTimer { this };
    mOutlineTimer->setSingleShot(true);
    mOutlineTimer->setInterval(250);
    connect(mOutlineTimer, &QTimer::timeout, this, [this]()
    {
        if (mOutlineProxy && mOutlineProxy->isActive())
        {
            mOutlineProxy->refresh();
        }
    });

    connect(this, &SuEditor::textChanged, this, [this]()
    {
        mParsedResultValid = false;
        schedulePreview();
        if (mOutlineProxy && mOutlineProxy->isActive())
        {
            mOutlineTimer->start();
        }
    });

    setViewMode(mMode);
    schedulePreview();
}

SuMarkdownEditor::~SuMarkdownEditor()
{
    delete mHighlighter;
    mHighlighter = nullptr;
}

QToolBar* SuMarkdownEditor::topRightToolBar() const
{
    return mToolBar;
}

SuMarkdownEditor::ViewMode SuMarkdownEditor::viewMode() const
{
    return mMode;
}

void SuMarkdownEditor::setViewMode(ViewMode mode)
{
    mMode = mode;
    if (mEditorOnlyAction)
    {
        mEditorOnlyAction->setChecked(mode == ViewMode::EditorOnly);
    }
    if (mSplitAction)
    {
        mSplitAction->setChecked(mode == ViewMode::EditorAndPreview);
    }
    if (mPreviewOnlyAction)
    {
        mPreviewOnlyAction->setChecked(mode == ViewMode::PreviewOnly);
    }
    if (mSourcePane)
    {
        mSourcePane->setVisible(mode != ViewMode::PreviewOnly);
    }
    if (mPreviewPane)
    {
        mPreviewPane->setVisible(mode != ViewMode::EditorOnly);
    }
}

SuHtmlView* SuMarkdownEditor::previewWidget() const
{
    return mPreview;
}

void SuMarkdownEditor::saveExtraState(QVariantMap& state) const
{
    SuTextEditor::saveExtraState(state);
    state.insert(QStringLiteral("markdownMode"), static_cast<int>(mMode));
}

void SuMarkdownEditor::restoreExtraState(const QVariantMap& state)
{
    SuTextEditor::restoreExtraState(state);
    if (state.contains(QStringLiteral("markdownMode")))
    {
        const int mode = state.value(QStringLiteral("markdownMode")).toInt();
        if (mode >= static_cast<int>(ViewMode::EditorOnly) && mode <= static_cast<int>(ViewMode::PreviewOnly))
        {
            setViewMode(static_cast<ViewMode>(mode));
        }
    }
}

void SuMarkdownEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    schedulePreview();
    if (mOutlineProxy && mOutlineProxy->isActive())
    {
        mOutlineProxy->refresh();
    }
}

void SuMarkdownEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    schedulePreview();
    if (mOutlineProxy && mOutlineProxy->isActive())
    {
        mOutlineProxy->refresh();
    }
}

void SuMarkdownEditor::documentPathChanged(const QString& oldPath, const QString& newPath)
{
    Q_UNUSED(oldPath)
    Q_UNUSED(newPath)
    schedulePreview();
}

void SuMarkdownEditor::showFind()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->showFind();
        return;
    }
    SuTextEditor::showFind();
}

void SuMarkdownEditor::showReplace()
{
    if (usePreviewFind() && mPreviewFind)
    {
        // The preview is read-only; Replace degrades to Find, as on any read-only viewer.
        mPreviewFind->showFind();
        return;
    }
    SuTextEditor::showReplace();
}

void SuMarkdownEditor::findNext()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->findNext();
        return;
    }
    SuTextEditor::findNext();
}

void SuMarkdownEditor::findPrevious()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->findPrevious();
        return;
    }
    SuTextEditor::findPrevious();
}

SuOutlineProxyModel* SuMarkdownEditor::createOutlineModel()
{
    auto* proxy = new SuMarkdownOutlineProxyModel { this };
    auto* symbols = new SuMarkdownOutlineModel { this };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    proxy->setEditor(this);
    mOutlineProxy = proxy;
    return proxy;
}

void SuMarkdownEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuMarkdownEditor::retranslateUi()
{
    SuTextEditor::retranslateUi();

    if (mEditorOnlyAction)
    {
        mEditorOnlyAction->setText(tr("Editor Only"));
        mEditorOnlyAction->setToolTip(tr("Show only the Markdown source"));
    }
    if (mSplitAction)
    {
        mSplitAction->setText(tr("Editor and Preview"));
        mSplitAction->setToolTip(tr("Show the source and the preview side by side"));
    }
    if (mPreviewOnlyAction)
    {
        mPreviewOnlyAction->setText(tr("Preview Only"));
        mPreviewOnlyAction->setToolTip(tr("Show only the rendered preview"));
    }
}

void SuMarkdownEditor::reloadTheme()
{
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
    }
    if (mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    renderPreview();
}

void SuMarkdownEditor::schedulePreview()
{
    if (mPreviewTimer)
    {
        mPreviewTimer->start();
    }
}

void SuMarkdownEditor::renderPreview()
{
    if (!mPreview)
    {
        return;
    }
    const int scroll = mPreview->verticalScrollBar() ? mPreview->verticalScrollBar()->value() : 0;
    const QUrl base = previewBaseUrl();
    if (mPreview->baseUrl() != base)
    {
        mPreview->setBaseUrl(base);
    }
    const QPalette colors = previewPalette();
    if (mPreview->palette() != colors)
    {
        mPreview->setPalette(colors);
    }
    const QString css = previewStyleSheet();
    if (mPreview->documentStyleSheet() != css)
    {
        mPreview->setDocumentStyleSheet(css);
    }
    const SuMarkdownRenderer::Result& rendered = parsedMarkdown();
    mPreviewCodeBlocks = rendered.codeBlocks;
    mPreviewHeadings = rendered.headings;
    mPreview->setHtml(rendered.html);
    mPreviewText = text();
    if (QScrollBar* bar = mPreview->verticalScrollBar())
    {
        bar->setValue(qMin(scroll, bar->maximum()));
    }
    if (mPendingPreviewSyncPosition >= 0)
    {
        syncPreviewToSourcePosition(mPendingPreviewSyncPosition);
    }
    if (mPreviewFind)
    {
        mPreviewFind->refreshIfVisible();
    }
}

QUrl SuMarkdownEditor::previewBaseUrl() const
{
    const QString path = filePath();
    if (path.isEmpty())
    {
        return {};
    }
    // The Markdown file itself is the base URL: relative links and images resolve against its
    // directory, and fragment-only links resolve to the same document with a fragment.
    return QUrl::fromLocalFile(path);
}

QPalette SuMarkdownEditor::previewPalette() const
{
    // The preview follows the effective editor theme (including a pinned theme when Follow the
    // UI theme is off), not the raw UI palette of the preview widget.
    QPalette colors = QApplication::palette();
    colors.setColor(QPalette::Base, mTheme.background());
    colors.setColor(QPalette::Text, mTheme.foreground());
    colors.setColor(QPalette::Window, mTheme.background());
    colors.setColor(QPalette::WindowText, mTheme.foreground());
    colors.setColor(QPalette::Highlight, mTheme.selectionBackground());
    colors.setColor(QPalette::HighlightedText, mTheme.selectionForeground());
    return colors;
}

QString SuMarkdownEditor::previewStyleSheet() const
{
    return SuMarkdownPreviewStyle::styleSheet(previewPalette());
}

void SuMarkdownEditor::handlePreviewLink(const QUrl& url)
{
    if (!mPreview || !url.isValid())
    {
        return;
    }

    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("gusu-copy"))
    {
        bool ok = false;
        const int index = url.path().toInt(&ok);
        if (ok && index >= 0 && index < mPreviewCodeBlocks.size())
        {
            QApplication::clipboard()->setText(mPreviewCodeBlocks.at(index));
        }
        return;
    }

    const QString fragment = url.hasFragment() ? url.fragment(QUrl::FullyDecoded) : QString();
    if (!fragment.isEmpty())
    {
        bool sameDocument = url.scheme().isEmpty() && url.path().isEmpty();
        if (!sameDocument && url.isLocalFile() && !filePath().isEmpty())
        {
            const QUrl withoutFragment = url.adjusted(QUrl::RemoveFragment);
            sameDocument = QFileInfo { withoutFragment.toLocalFile() }.absoluteFilePath() ==
                           QFileInfo { filePath() }.absoluteFilePath();
        }
        if (sameDocument)
        {
            mPreview->scrollToAnchor(fragment);
            return;
        }
    }

    QUrl resolved = url;
    if (resolved.isRelative())
    {
        const QUrl base = previewBaseUrl();
        if (base.isEmpty())
        {
            return;
        }
        resolved = base.resolved(resolved);
    }

    if (resolved.isLocalFile())
    {
        QUrl fileUrl = resolved;
        fileUrl.setQuery(QString {});
        fileUrl.setFragment(QString {});
        const QString target = fileUrl.toLocalFile();
        if (target.isEmpty() || !QFileInfo { target }.isFile())
        {
            return;
        }
        if (auto* service = SuServices::get<SuEditorService>())
        {
            service->openFile(this, target);
        }
        return;
    }

    const QString resolvedScheme = resolved.scheme().toLower();
    if (resolvedScheme == QLatin1String { "http" } || resolvedScheme == QLatin1String { "https" } ||
        resolvedScheme == QLatin1String { "mailto" })
    {
        QDesktopServices::openUrl(resolved);
    }
}

void SuMarkdownEditor::revealPosition(int position, bool center)
{
    SuTextEditor::revealPosition(position, center);
    syncPreviewToSourcePosition(position);
}

void SuMarkdownEditor::revealRange(int start, int end)
{
    SuTextEditor::revealRange(start, end);
    if (end > start)
    {
        syncPreviewToSourcePosition(start);
    }
}

void SuMarkdownEditor::syncPreviewToSourcePosition(int position)
{
    if (!mPreview)
    {
        return;
    }
    if (mPreviewHeadings.isEmpty() || mPreviewText != text())
    {
        // The preview has not rendered this revision yet; apply the position after the next
        // render, when its heading ids and HTML belong to the same parse.
        mPendingPreviewSyncPosition = position;
        return;
    }
    int index = -1;
    for (int i = 0; i < mPreviewHeadings.size(); ++i)
    {
        if (mPreviewHeadings.at(i).position <= position)
        {
            index = i;
        }
        else
        {
            break;
        }
    }
    if (index < 0)
    {
        return;
    }
    const QString& anchor = mPreviewHeadings.at(index).id;
    if (!anchor.isEmpty())
    {
        mPreview->scrollToAnchor(anchor);
    }
}

const SuMarkdownRenderer::Result& SuMarkdownEditor::parsedMarkdown()
{
    const QString current = text();
    if (!mParsedResultValid || mParsedText != current)
    {
        mParsedResult = SuMarkdownRenderer::render(current);
        mParsedText = current;
        mParsedResultValid = true;
    }
    return mParsedResult;
}

void SuMarkdownEditor::showPreviewImage(const QUrl& url)
{
    if (!url.isLocalFile())
    {
        return;
    }
    const QString path = url.toLocalFile();
    if (path.isEmpty() || !QFileInfo { path }.isFile())
    {
        return;
    }
    auto* viewer = new SuMarkdownImageViewer { path, this };
    viewer->show();
}

bool SuMarkdownEditor::usePreviewFind() const
{
    if (!mPreviewPane || !mPreview || mPreview->isHidden())
    {
        return false;
    }
    if (mMode == ViewMode::PreviewOnly)
    {
        return true;
    }
    QWidget* focus = QApplication::focusWidget();
    return focus && (focus == mPreviewPane || mPreviewPane->isAncestorOf(focus));
}

QT_END_NAMESPACE
