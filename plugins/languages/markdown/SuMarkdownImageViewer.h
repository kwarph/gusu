// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE

class SuImageViewer;

/**
 * @class SuMarkdownImageViewer
 * @brief The Markdown lightbox opened when a preview image is clicked.
 *
 * @details Wraps the generic SuImageViewer in a dark, modeless dialog. Escape and the context
 * menu close it; the viewer's context menu hands the local file to the system image viewer.
 * The dialog deletes itself on close, so the user can keep editing while it is open.
 */
class GUSU_EXPORT SuMarkdownImageViewer : public QDialog
{
    Q_OBJECT
public:
    explicit SuMarkdownImageViewer(const QString& path, QWidget* parent = nullptr);
    ~SuMarkdownImageViewer() override;

    QString imagePath() const;
    bool hasImage() const;
    SuImageViewer* viewer() const;

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    SuImageViewer* mViewer { nullptr };
};

QT_END_NAMESPACE
