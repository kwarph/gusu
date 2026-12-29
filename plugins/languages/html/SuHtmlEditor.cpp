// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlEditor.h"

#include "SuHtmlPreviewFind.h"
#include "SuHtmlTreeSitter.h"

#include "SuHtmlView.h"

#include "SuDocumentSyntax.h"
#include "SuEditorService.h"
#include "SuEditorThemeManager.h"
#include "SuFindBar.h"
#include "SuHighlighter.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuTextViewer.h"
#include "SuToolBar.h"
#include "SuTreeSitterHighlighter.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QPalette>
#include <QScrollBar>
#include <QSplitter>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuHtmlEditor::SuHtmlEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());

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
        mSplitter->setObjectName(QStringLiteral("htmlSplitter"));
        mSplitter->setChildrenCollapsible(false);

        mSourcePane = new QWidget { mSplitter };
        mSourcePane->setObjectName(QStringLiteral("htmlSourcePane"));
        auto* sourceLayout = new QVBoxLayout { mSourcePane };
        sourceLayout->setContentsMargins(0, 0, 0, 0);
        sourceLayout->setSpacing(0);
        if (editorFindBar)
        {
            editorFindBar->setObjectName(QStringLiteral("htmlEditorFindBar"));
            sourceLayout->addWidget(editorFindBar);
        }
        sourceLayout->addWidget(viewerWidget, 1);
        mSplitter->addWidget(mSourcePane);

        mPreviewPane = new QWidget { mSplitter };
        mPreviewPane->setObjectName(QStringLiteral("htmlPreviewPane"));
        auto* previewLayout = new QVBoxLayout { mPreviewPane };
        previewLayout->setContentsMargins(0, 0, 0, 0);
        previewLayout->setSpacing(0);
        mPreviewFindBar = new SuFindBar { mPreviewPane };
        mPreviewFindBar->setObjectName(QStringLiteral("htmlPreviewFindBar"));
        mPreviewFindBar->hide();
        previewLayout->addWidget(mPreviewFindBar);

        mPreview = new SuHtmlView { mPreviewPane };
        mPreview->setObjectName(QStringLiteral("htmlPreview"));
        previewLayout->addWidget(mPreview, 1);
        mPreviewFind = new SuHtmlPreviewFind { mPreview, mPreviewFindBar, this };
        connect(mPreview, &SuHtmlView::linkClicked, this, &SuHtmlEditor::handlePreviewLink);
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
    mToolBar->setObjectName(QStringLiteral("htmlToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mModeGroup = new QActionGroup { this };
    mModeGroup->setExclusive(true);

    mEditorOnlyAction = new QAction { tr("Editor Only"), this };
    mEditorOnlyAction->setObjectName(QStringLiteral("htmlModeEditor"));
    mEditorOnlyAction->setCheckable(true);
    mEditorOnlyAction->setIcon(SuIcons::icon(SuIconNames::PreviewSource));
    mEditorOnlyAction->setToolTip(tr("Show only the HTML source"));
    mModeGroup->addAction(mEditorOnlyAction);

    mSplitAction = new QAction { tr("Editor and Preview"), this };
    mSplitAction->setObjectName(QStringLiteral("htmlModeSplit"));
    mSplitAction->setCheckable(true);
    mSplitAction->setIcon(SuIcons::icon(SuIconNames::PreviewSplit));
    mSplitAction->setToolTip(tr("Show the source and the preview side by side"));
    mModeGroup->addAction(mSplitAction);

    mPreviewOnlyAction = new QAction { tr("Preview Only"), this };
    mPreviewOnlyAction->setObjectName(QStringLiteral("htmlModePreview"));
    mPreviewOnlyAction->setCheckable(true);
    mPreviewOnlyAction->setIcon(SuIcons::icon(SuIconNames::PreviewRendered));
    mPreviewOnlyAction->setToolTip(tr("Show only the rendered HTML preview"));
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

    connect(this, &SuEditor::textChanged, this, [this]()
    {
        schedulePreview();
    });

    setViewMode(mMode);
    schedulePreview();
}

SuHtmlEditor::~SuHtmlEditor()
{
    SuHighlighter* highlighter = mHighlighter;
    mHighlighter = nullptr;
    delete highlighter;
}

QToolBar* SuHtmlEditor::topRightToolBar() const
{
    return mToolBar;
}

SuHtmlEditor::ViewMode SuHtmlEditor::viewMode() const
{
    return mMode;
}

void SuHtmlEditor::setViewMode(ViewMode mode)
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

SuHtmlView* SuHtmlEditor::previewWidget() const
{
    return mPreview;
}

void SuHtmlEditor::saveExtraState(QVariantMap& state) const
{
    SuTextEditor::saveExtraState(state);
    state.insert(QStringLiteral("htmlMode"), static_cast<int>(mMode));
}

void SuHtmlEditor::restoreExtraState(const QVariantMap& state)
{
    SuTextEditor::restoreExtraState(state);
    if (state.contains(QStringLiteral("htmlMode")))
    {
        const int mode = state.value(QStringLiteral("htmlMode")).toInt();
        if (mode >= static_cast<int>(ViewMode::EditorOnly) && mode <= static_cast<int>(ViewMode::PreviewOnly))
        {
            setViewMode(static_cast<ViewMode>(mode));
        }
    }
}

void SuHtmlEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
    schedulePreview();
}

void SuHtmlEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
    schedulePreview();
}

void SuHtmlEditor::documentPathChanged(const QString& oldPath, const QString& newPath)
{
    Q_UNUSED(oldPath)
    Q_UNUSED(newPath)
    schedulePreview();
}

void SuHtmlEditor::installSyntaxForDocument()
{
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suHtmlTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suHtmlHighlightSnapshot(text);
        });
    }
}

void SuHtmlEditor::installHighlighter()
{
    delete mHighlighter;
    mHighlighter = nullptr;

    auto* syntax = documentSyntax();
    if (!syntax || !syntax->isAvailable())
    {
        return;
    }
    auto* candidate = new SuTreeSitterHighlighter { document(), syntax };
    if (!candidate->isAvailable())
    {
        delete candidate;
        return;
    }
    mHighlighter = candidate;
    mHighlighter->setTheme(mTheme);
    mThemeDirty = false;
}

void SuHtmlEditor::reloadTheme()
{
    // The viewer palette is overwritten by the editor theme, so the UI palette is the source.
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
    }
    if (mPreview)
    {
        renderPreview();
    }
    if (!mHighlighter)
    {
        return;
    }
    if (isVisible())
    {
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
    else
    {
        mThemeDirty = true;
    }
}

void SuHtmlEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuHtmlEditor::retranslateUi()
{
    SuTextEditor::retranslateUi();

    if (mEditorOnlyAction)
    {
        mEditorOnlyAction->setText(tr("Editor Only"));
        mEditorOnlyAction->setToolTip(tr("Show only the HTML source"));
    }
    if (mSplitAction)
    {
        mSplitAction->setText(tr("Editor and Preview"));
        mSplitAction->setToolTip(tr("Show the source and the preview side by side"));
    }
    if (mPreviewOnlyAction)
    {
        mPreviewOnlyAction->setText(tr("Preview Only"));
        mPreviewOnlyAction->setToolTip(tr("Show only the rendered HTML preview"));
    }
}

void SuHtmlEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
}

void SuHtmlEditor::showFind()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->showFind();
        return;
    }
    SuTextEditor::showFind();
}

void SuHtmlEditor::showReplace()
{
    if (usePreviewFind() && mPreviewFind)
    {
        // The preview is read-only; Replace degrades to Find.
        mPreviewFind->showFind();
        return;
    }
    SuTextEditor::showReplace();
}

void SuHtmlEditor::findNext()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->findNext();
        return;
    }
    SuTextEditor::findNext();
}

void SuHtmlEditor::findPrevious()
{
    if (usePreviewFind() && mPreviewFind)
    {
        mPreviewFind->findPrevious();
        return;
    }
    SuTextEditor::findPrevious();
}

void SuHtmlEditor::schedulePreview()
{
    if (mPreviewTimer)
    {
        mPreviewTimer->start();
    }
}

void SuHtmlEditor::renderPreview()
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
    mPreview->setHtml(text());
    if (QScrollBar* bar = mPreview->verticalScrollBar())
    {
        bar->setValue(qMin(scroll, bar->maximum()));
    }
    if (mPreviewFind)
    {
        mPreviewFind->refreshIfVisible();
    }
}

QUrl SuHtmlEditor::previewBaseUrl() const
{
    const QString path = filePath();
    if (path.isEmpty())
    {
        return {};
    }
    // The HTML file itself is the base URL: relative links and images resolve against its
    // directory, and fragment-only links resolve to the same document.
    return QUrl::fromLocalFile(path);
}

QPalette SuHtmlEditor::previewPalette() const
{
    QPalette colors = QApplication::palette();
    colors.setColor(QPalette::Base, mTheme.background());
    colors.setColor(QPalette::Text, mTheme.foreground());
    colors.setColor(QPalette::Window, mTheme.background());
    colors.setColor(QPalette::WindowText, mTheme.foreground());
    colors.setColor(QPalette::Highlight, mTheme.selectionBackground());
    colors.setColor(QPalette::HighlightedText, mTheme.selectionForeground());
    return colors;
}

void SuHtmlEditor::handlePreviewLink(const QUrl& url)
{
    if (!mPreview || !url.isValid())
    {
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

bool SuHtmlEditor::usePreviewFind() const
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
