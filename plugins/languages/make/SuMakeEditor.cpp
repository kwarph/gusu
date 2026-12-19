// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMakeEditor.h"

#include "SuMakeTreeSitter.h"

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

SuMakeEditor::SuMakeEditor(QWidget* parent) :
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

SuMakeEditor::~SuMakeEditor()
{
    delete mHighlighter;
    mHighlighter = nullptr;
}

void SuMakeEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuMakeEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuMakeEditor::installSyntaxForDocument()
{
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suMakeTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suMakeHighlightSnapshot(text);
        });
    }
}

void SuMakeEditor::installHighlighter()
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

void SuMakeEditor::reloadTheme()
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

void SuMakeEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuMakeEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

void SuMakeEditor::toggleLineComment()
{
    toggleSelectedLines(QStringLiteral("#"));
}

void SuMakeEditor::toggleEndOfLineComment()
{
    toggleSelectedLineEnds(QStringLiteral("#"));
}

QHash<QString, QcwCommandHandler*> SuMakeEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    if (mDefinitionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::GoToDefinition), mDefinitionHandler);
    }
    return handlers;
}

std::optional<SuMakeEditor::Link> SuMakeEditor::linkAt(int offset) const
{
    const QString source = text();
    if (offset < 0 || isSnapshot() || source.isEmpty() || offset >= source.size())
    {
        return std::nullopt;
    }

    const int lineStart = source.lastIndexOf(QLatin1Char('\n'), qMax(0, offset - 1)) + 1;
    for (int i = lineStart; i < offset; ++i)
    {
        if (source.at(i) == QLatin1Char('#'))
        {
            return std::nullopt;
        }
    }

    const auto isTokenChar = [](QChar c)
    {
        return !c.isSpace() && c != QLatin1Char('#') && c != QLatin1Char(':') && c != QLatin1Char('=') &&
               c != QLatin1Char(',') && c != QLatin1Char('(') && c != QLatin1Char(')') &&
               c != QLatin1Char('|') && c != QLatin1Char('&');
    };
    if (!isTokenChar(source.at(offset)))
    {
        return std::nullopt;
    }
    int start = offset;
    while (start > lineStart && isTokenChar(source.at(start - 1)))
    {
        --start;
    }
    int end = offset + 1;
    while (end < source.size() && isTokenChar(source.at(end)))
    {
        ++end;
    }

    QString token = source.mid(start, end - start);
    if (token.startsWith(QLatin1Char('-')) && token.size() > 1)
    {
        ++start;
        token.remove(0, 1);
    }
    if (token.size() >= 2 && (token.front() == QLatin1Char('"') || token.front() == QLatin1Char('\'')) &&
        token.back() == token.front())
    {
        ++start;
        token = token.mid(1, token.size() - 2);
    }
    if (token.isEmpty() || token.contains(QLatin1Char('$')) || token.contains(QLatin1Char('%')) ||
        token.contains(QLatin1Char('*')) || token.contains(QLatin1Char('?')))
    {
        return std::nullopt;
    }

    const QDir base { QFileInfo { filePath() }.absolutePath() };
    const QString path = QDir::cleanPath(base.filePath(token));
    if (!QFileInfo { path }.isFile())
    {
        return std::nullopt;
    }
    return Link { path, start, start + static_cast<int>(token.size()) };
}

bool SuMakeEditor::openLinkAt(int offset)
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

void SuMakeEditor::updateLinkHover(int offset, bool controlPressed)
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
        viewer->setDecorations(QStringLiteral("make/link-hover"), { decoration });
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

void SuMakeEditor::clearLinkHover()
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
        viewer->clearDecorations(QStringLiteral("make/link-hover"));
        if (auto* viewport = viewer->viewportWidget())
        {
            viewport->setCursor(mLinkHoverCursor);
        }
    }
}

bool SuMakeEditor::eventFilter(QObject* watched, QEvent* event)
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
