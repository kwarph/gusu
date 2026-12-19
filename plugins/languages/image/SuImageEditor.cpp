// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuImageEditor.h"
#include "SuImageViewer.h"

#include "SuEditorTopics.h"
#include "SuSelectionKeys.h"

#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QDir>
#include <QFileInfo>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuImageEditor::SuImageEditor(QWidget* parent) :
    SuEditor { parent }
{
    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    mViewer = new SuImageViewer { this };
    layout->addWidget(mViewer, 1);
    setFocusProxy(mViewer);
}

SuImageEditor::~SuImageEditor() = default;

void SuImageEditor::openPath(const QString& path)
{
    mPath = path;
    mViewer->load(path);
    refreshTitle();
    publishEvent(SuEditorTopics::Opened);
}

QString SuImageEditor::filePath() const
{
    return mPath;
}

bool SuImageEditor::saveDocument(QString* error)
{
    if (error)
    {
        error->clear();
    }
    // The view never edits the image, so there is nothing to write.
    return true;
}

bool SuImageEditor::reloadDocument(QString* error)
{
    if (mPath.isEmpty())
    {
        if (error)
        {
            *error = tr("No image file");
        }
        return false;
    }
    const bool ok = mViewer->load(mPath);
    if (!ok && error)
    {
        *error = mViewer->errorString();
    }
    return ok;
}

bool SuImageEditor::isModified() const
{
    return false;
}

bool SuImageEditor::isReadOnly() const
{
    return true;
}

QString SuImageEditor::text() const
{
    return {};
}

void SuImageEditor::revealPosition(int /*position*/, bool /*center*/)
{
}

void SuImageEditor::revealRange(int /*start*/, int /*end*/)
{
}

int SuImageEditor::positionAt(int /*line*/, int /*column*/) const
{
    return 0;
}

void SuImageEditor::refreshTitle()
{
    updateTitle();
}

void SuImageEditor::fileMoved(const QString& newPath)
{
    mPath = newPath;
    refreshTitle();
    publishEvent(SuEditorTopics::PathChanged);
}

void SuImageEditor::showEvent(QShowEvent* event)
{
    SuEditor::showEvent(event);

    if (QcwWindow* window = owningWindow())
    {
        disconnect(mCurrentViewConnection);
        mCurrentViewConnection = connect(window, &QcwWindow::currentViewChanged, this, [this](QcwView* view)
        {
            if (view == this)
            {
                publishActivation();
            }
        });
    }

    // The view is shown before the window finishes making it current.
    QTimer::singleShot(0, this, [this]()
    {
        publishActivation();
        refreshTitle();
    });
}

void SuImageEditor::publishActivation()
{
    QcwWindow* window = owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics || window->currentView() != this)
    {
        return;
    }

    QVariantMap activation;
    if (!mPath.isEmpty())
    {
        activation.insert(QString(SuSelectionKeys::Path), mPath);
    }
    topics->publish(QString(SuSelectionKeys::CurrentEditorTopic), activation);
    // The image has no symbols; clear the Outline selection left by the previous editor.
    topics->publish(QString(SuSelectionKeys::SelectionTopic), {});
}

void SuImageEditor::publishEvent(QLatin1String topic)
{
    QVariantMap payload;
    if (!mPath.isEmpty())
    {
        payload.insert(QString(SuEditorTopics::PathKey), mPath);
    }
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString(topic), payload);
    }
}

void SuImageEditor::updateTitle()
{
    const QString fileName = mPath.isEmpty() ? tr("Untitled") : QFileInfo { mPath }.fileName();
    QString title = fileName;
    if (QcwWindow* window = owningWindow(); window && !mPath.isEmpty())
    {
        for (SuEditor* other : window->findChildren<SuEditor*>())
        {
            if (other == this || other->filePath().isEmpty() || other->filePath() == mPath)
            {
                continue;
            }
            if (QFileInfo { other->filePath() }.fileName() == fileName)
            {
                title = QFileInfo { mPath }.dir().dirName() + QLatin1Char { '/' } + fileName;
                break;
            }
        }
    }
    setWindowTitle(title);
    if (QcwWindow* window = owningWindow())
    {
        for (QcwTabFolder* folder : window->findChildren<QcwTabFolder*>())
        {
            const int index = folder->indexOf(this);
            if (index >= 0)
            {
                folder->setTabText(index, title);
                folder->setTabToolTip(index, mPath);
                break;
            }
        }
    }
}

QT_END_NAMESPACE
