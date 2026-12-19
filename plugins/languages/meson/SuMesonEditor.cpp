// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonEditor.h"

#include "SuMesonTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuServices.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QMouseEvent>
#include <QTextDocument>

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuMesonEditor::SuMesonEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());
    installHighlighter();

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }

    if (auto* viewer = textViewer())
    {
        if (auto* viewport = viewer->viewportWidget())
        {
            viewport->installEventFilter(this);
        }
    }

    auto* definition = new QcwLambdaCommandHandler { this };
    definition->onExecute([this](const QVariantMap&)
    {
        openLinkAt(currentOffset());
    });
    definition->onEnabled([this]()
    {
        return !isSnapshot() && linkAt(currentOffset()).has_value();
    });
    mDefinitionHandler = definition;
}

SuMesonEditor::~SuMesonEditor()
{
    delete mHighlighter;
    mHighlighter = nullptr;
}

void SuMesonEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuMesonEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuMesonEditor::installSyntaxForDocument()
{
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suMesonTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suMesonHighlightSnapshot(text);
        });
    }
}

void SuMesonEditor::installHighlighter()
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

void SuMesonEditor::reloadTheme()
{
    // The viewer palette is overwritten by the editor theme, so the UI palette is the source.
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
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

void SuMesonEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuMesonEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

void SuMesonEditor::toggleLineComment()
{
    toggleSelectedLines(QStringLiteral("#"));
}

void SuMesonEditor::toggleEndOfLineComment()
{
    toggleSelectedLineEnds(QStringLiteral("#"));
}

QHash<QString, QcwCommandHandler*> SuMesonEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    if (mDefinitionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::GoToDefinition), mDefinitionHandler);
    }
    return handlers;
}

std::optional<SuMesonEditor::Link> SuMesonEditor::linkAt(int offset) const
{
    const QString source = text();
    if (offset < 0 || isSnapshot() || source.isEmpty() || offset >= source.size())
    {
        return std::nullopt;
    }

    int lineStart = source.lastIndexOf(QLatin1Char('\n'), qMax(0, offset - 1)) + 1;
    int start = offset;
    while (start >= lineStart && start < source.size() && source.at(start) != QLatin1Char('\'') &&
           source.at(start) != QLatin1Char('"'))
    {
        --start;
    }
    if (start < lineStart)
    {
        return std::nullopt;
    }
    for (int i = lineStart; i < start; ++i)
    {
        if (source.at(i) == QLatin1Char('#'))
        {
            return std::nullopt;
        }
    }
    // An escaped quote is part of the string, not its delimiter.
    int backslashes = 0;
    for (int i = start - 1; i >= 0 && source.at(i) == QLatin1Char('\\'); --i)
    {
        ++backslashes;
    }
    if (backslashes % 2 == 1)
    {
        return std::nullopt;
    }

    const QChar quote = source.at(start);
    int end = start + 1;
    while (end < source.size() && source.at(end) != quote)
    {
        if (source.at(end) == QLatin1Char('\\'))
        {
            ++end;
        }
        ++end;
    }
    if (end >= source.size() || offset > end)
    {
        return std::nullopt;
    }

    QString value = source.mid(start + 1, end - start - 1);
    if (value.isEmpty() || value.contains(QLatin1Char('@')) || value.contains(QLatin1Char('$')))
    {
        return std::nullopt;
    }
    value.replace(QStringLiteral("\\'"), QStringLiteral("'"));
    value.replace(QStringLiteral("\\\""), QStringLiteral("\""));
    value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));

    const QDir base { QFileInfo { filePath() }.absolutePath() };
    QString path = QDir::cleanPath(base.filePath(value));
    if (QFileInfo { path }.isDir())
    {
        path = QDir { path }.filePath(QStringLiteral("meson.build"));
    }
    if (!QFileInfo { path }.isFile())
    {
        return std::nullopt;
    }
    return Link { path, start + 1, end };
}

bool SuMesonEditor::openLinkAt(int offset)
{
    const std::optional<Link> link = linkAt(offset);
    if (!link)
    {
        return false;
    }
    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return false;
    }
    service->openFile(this, link->path);
    return true;
}

void SuMesonEditor::updateLinkHover(int offset, bool controlPressed)
{
    const std::optional<Link> link = controlPressed ? linkAt(offset) : std::nullopt;
    if (!link)
    {
        clearLinkHover();
        return;
    }
    auto* viewer = textViewer();
    if (!viewer)
    {
        return;
    }
    if (!mLinkHoverActive || link->start != mLinkHoverStart || link->end != mLinkHoverEnd)
    {
        QColor color = viewer->palette().color(QPalette::Link);
        if (!color.isValid())
        {
            color = viewer->palette().color(QPalette::Highlight);
        }
        SuTextDecoration decoration;
        decoration.start = link->start;
        decoration.length = link->end - link->start;
        decoration.foreground = color;
        decoration.underline = SuUnderlineStyle::Single;
        decoration.underlineColor = color;
        viewer->setDecorations(QStringLiteral("meson/link-hover"), { decoration });
        mLinkHoverStart = link->start;
        mLinkHoverEnd = link->end;
    }
    if (!mLinkHoverActive)
    {
        mLinkHoverCursor = viewer->viewportWidget()->cursor();
        mLinkHoverActive = true;
    }
    viewer->viewportWidget()->setCursor(Qt::PointingHandCursor);
}

void SuMesonEditor::clearLinkHover()
{
    if (!mLinkHoverActive)
    {
        return;
    }
    mLinkHoverActive = false;
    mLinkHoverStart = -1;
    mLinkHoverEnd = -1;
    if (auto* viewer = textViewer())
    {
        viewer->clearDecorations(QStringLiteral("meson/link-hover"));
        if (auto* viewport = viewer->viewportWidget())
        {
            viewport->setCursor(mLinkHoverCursor);
        }
    }
}

bool SuMesonEditor::eventFilter(QObject* watched, QEvent* event)
{
    auto* viewer = textViewer();
    if (viewer && watched == viewer->viewportWidget())
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton && mouse->modifiers().testFlag(Qt::ControlModifier) &&
                openLinkAt(viewer->positionAt(mouse->position().toPoint())))
            {
                clearLinkHover();
                return true;
            }
            break;
        }
        case QEvent::MouseMove:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            updateLinkHover(viewer->positionAt(mouse->position().toPoint()),
                            mouse->modifiers().testFlag(Qt::ControlModifier));
            break;
        }
        case QEvent::Leave:
        case QEvent::Wheel:
            clearLinkHover();
            break;
        default:
            break;
        }
    }
    return SuTextEditor::eventFilter(watched, event);
}

QT_END_NAMESPACE
