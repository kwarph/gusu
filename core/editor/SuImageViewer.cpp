// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuImageViewer.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QEvent>
#include <QImageReader>
#include <QMenu>
#include <QPainter>
#include <QUrl>

QT_BEGIN_NAMESPACE

SuImageViewer::SuImageViewer(QWidget* parent) :
    QWidget { parent }
{
    setObjectName(QStringLiteral("suImageViewer"));
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

SuImageViewer::~SuImageViewer() = default;

bool SuImageViewer::load(const QString& path)
{
    mPath = path;
    QImageReader reader { path };
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull())
    {
        mImage = {};
        mError = reader.errorString().trimmed();
        mLoadFailed = true;
        updateGeometry();
        update();
        emit imageLoaded(false);
        return false;
    }

    mImage = image;
    mError.clear();
    mLoadFailed = false;
    updateGeometry();
    update();
    emit imageLoaded(true);
    return true;
}

void SuImageViewer::clear()
{
    mPath.clear();
    mImage = {};
    mError.clear();
    mLoadFailed = false;
    updateGeometry();
    update();
}

QString SuImageViewer::imagePath() const
{
    return mPath;
}

bool SuImageViewer::hasImage() const
{
    return !mImage.isNull();
}

QImage SuImageViewer::image() const
{
    return mImage;
}

QSize SuImageViewer::imageSize() const
{
    return mImage.size();
}

QString SuImageViewer::errorString() const
{
    if (mLoadFailed && mError.isEmpty())
    {
        return tr("Unable to open image");
    }
    return mError;
}

QSize SuImageViewer::sizeHint() const
{
    return mImage.isNull() ? QSize { 320, 240 } : mImage.size();
}

void SuImageViewer::paintEvent(QPaintEvent* event)
{
    QPainter painter { this };
    painter.fillRect(event->rect(), palette().color(QPalette::Base));

    if (mImage.isNull())
    {
        const QString message = errorString();
        if (!message.isEmpty())
        {
            painter.setPen(palette().color(QPalette::Text));
            painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, message);
        }
        return;
    }

    const QRect area = contentsRect();
    QSize targetSize = mImage.size();
    if (targetSize.width() > area.width() || targetSize.height() > area.height())
    {
        targetSize.scale(area.size(), Qt::KeepAspectRatio);
    }
    QRect target { QPoint(0, 0), targetSize };
    target.moveCenter(area.center());
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(target, mImage);
}

void SuImageViewer::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu { this };
    if (!mPath.isEmpty())
    {
        QAction* openAction = menu.addAction(tr("Open in External Viewer"));
        connect(openAction, &QAction::triggered, this, &SuImageViewer::openExternally);
    }
    emit contextMenuAboutToShow(&menu);
    if (!menu.isEmpty())
    {
        menu.exec(event->globalPos());
    }
    event->accept();
}

void SuImageViewer::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }
}

void SuImageViewer::retranslateUi()
{
    // The only stored text is the fallback error, resolved by errorString() at paint time.
    if (mLoadFailed)
    {
        update();
    }
}

void SuImageViewer::openExternally()
{
    if (!mPath.isEmpty())
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(mPath));
    }
}

QT_END_NAMESPACE
