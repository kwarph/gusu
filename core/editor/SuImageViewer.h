// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QImage>
#include <QSize>
#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE

class QEvent;
class QMenu;

/**
 * @class SuImageViewer
 * @brief The reusable image display widget behind the image editor and image lightboxes.
 *
 * @details Loads one local image through QImageReader (auto-transform aware), shows it centered
 * and scaled down to fit the available area, and offers the file to the system viewer from its
 * context menu. Small images are shown at natural size, not upscaled. The widget has no file
 * type or editor dependency; callers wrap it in a dialog or an editor view as needed. Its
 * contextMenuAboutToShow signal lets wrappers append actions such as Close.
 */
class GUSU_EXPORT SuImageViewer : public QWidget
{
    Q_OBJECT
public:
    explicit SuImageViewer(QWidget* parent = nullptr);
    ~SuImageViewer() override;

    /// Loads @p path, replacing any previous image. Returns false and sets errorString() on
    /// failure; a failed load still keeps imagePath() for "Open in External Viewer".
    bool load(const QString& path);
    void clear();

    QString imagePath() const;
    bool hasImage() const;
    QImage image() const;
    QSize imageSize() const;
    QString errorString() const;

    QSize sizeHint() const override;

signals:
    void imageLoaded(bool ok);
    void contextMenuAboutToShow(QMenu* menu);

protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void openExternally();
    void retranslateUi();

    QString mPath;
    QImage mImage;
    QString mError;
    bool mLoadFailed { false };
};

QT_END_NAMESPACE
