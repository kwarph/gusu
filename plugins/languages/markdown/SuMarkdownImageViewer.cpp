// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownImageViewer.h"

#include "SuImageViewer.h"

#include <QAction>
#include <QApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QScreen>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuMarkdownImageViewer::SuMarkdownImageViewer(const QString& path, QWidget* parent) :
    QDialog { parent }
{
    setObjectName(QStringLiteral("markdownImageViewer"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("%1 - Image").arg(QFileInfo { path }.fileName()));
    setStyleSheet(QStringLiteral("QDialog { background-color: #202020; }"));

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    mViewer = new SuImageViewer { this };
    QPalette dark = QApplication::palette();
    dark.setColor(QPalette::Base, QColor { 0x20, 0x20, 0x20 });
    dark.setColor(QPalette::Text, QColor { 0xf0, 0xf0, 0xf0 });
    dark.setColor(QPalette::Window, QColor { 0x20, 0x20, 0x20 });
    dark.setColor(QPalette::WindowText, QColor { 0xf0, 0xf0, 0xf0 });
    mViewer->setPalette(dark);
    mViewer->load(path);
    connect(mViewer, &SuImageViewer::contextMenuAboutToShow, this, [this](QMenu* menu)
    {
        menu->addSeparator();
        QAction* closeAction = menu->addAction(tr("Close"));
        connect(closeAction, &QAction::triggered, this, &QDialog::close);
    });
    layout->addWidget(mViewer, 1);

    QSize initial = mViewer->imageSize().isValid() ? mViewer->imageSize() : QSize { 320, 240 };
    const QScreen* screen = QGuiApplication::primaryScreen();
    const QSize available = screen ? screen->availableGeometry().size() : QSize { 1280, 800 };
    const QSize fit { qMax(320, static_cast<int>(available.width() * 0.85)),
                      qMax(240, static_cast<int>(available.height() * 0.85)) };
    if (initial.width() > fit.width() || initial.height() > fit.height())
    {
        initial.scale(fit, Qt::KeepAspectRatio);
    }
    resize(initial.expandedTo(QSize { 320, 240 }));
}

SuMarkdownImageViewer::~SuMarkdownImageViewer() = default;

QString SuMarkdownImageViewer::imagePath() const
{
    return mViewer ? mViewer->imagePath() : QString();
}

bool SuMarkdownImageViewer::hasImage() const
{
    return mViewer && mViewer->hasImage();
}

SuImageViewer* SuMarkdownImageViewer::viewer() const
{
    return mViewer;
}

void SuMarkdownImageViewer::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        close();
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

QT_END_NAMESPACE
