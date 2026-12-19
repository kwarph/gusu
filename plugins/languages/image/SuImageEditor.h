// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditor.h"

#include <QLatin1String>
#include <QMetaObject>
#include <QString>

QT_BEGIN_NAMESPACE

class QShowEvent;
class SuImageViewer;

/**
 * @class SuImageEditor
 * @brief The read-only editor view that shows one image in the editor area.
 *
 * @details Handles the SuEditor lifecycle (path, title, reload, file move, activation topics)
 * around the generic SuImageViewer widget. It has no text document and never modifies the file;
 * saving is a no-op and the view reports itself read-only. Closing the tab and reopening the file
 * simply reloads the image from disk.
 */
class SuImageEditor : public SuEditor
{
    Q_OBJECT
public:
    explicit SuImageEditor(QWidget* parent = nullptr);
    ~SuImageEditor() override;

    void openPath(const QString& path) override;
    QString filePath() const override;
    bool saveDocument(QString* error = nullptr) override;
    bool reloadDocument(QString* error = nullptr) override;
    bool isModified() const override;
    bool isReadOnly() const override;
    QString text() const override;
    void revealPosition(int position, bool center = false) override;
    void revealRange(int start, int end) override;
    int positionAt(int line, int column) const override;
    void refreshTitle() override;
    void fileMoved(const QString& newPath) override;

protected:
    void showEvent(QShowEvent* event) override;

private:
    void publishActivation();
    void publishEvent(QLatin1String topic);
    void updateTitle();

    QString mPath;
    SuImageViewer* mViewer { nullptr };
    QMetaObject::Connection mCurrentViewConnection;
};

QT_END_NAMESPACE
