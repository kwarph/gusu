// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCppNewFile.h"

#include <QDialog>

QT_BEGIN_NAMESPACE

class QLabel;
class QLineEdit;
class QPushButton;

/**
 * @class SuCppNewFileDialog
 * @brief Asks for the name and the directory of a file File > New is about to create.
 *
 * @details One dialog serves the three C++ entries: the kind decides the title, the name rule
 * (a class name for C++ Class, a file name for the other two), whether the optional namespace
 * field is shown (C++ Class only) and the preview line that lists the files the command will
 * write. The preview uses SuCppNewFile::fileNames(), so what the dialog shows is exactly what
 * gets created, extension included.
 *
 * The dialog only collects input: it never writes a file. The command asks SuCppNewFile::create()
 * once the dialog is accepted, which is what keeps the overwrite rule in one place.
 *
 * @see SuCppNewFile
 */
class SuCppNewFileDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @param kind What the command is about to create.
     * @param directory The directory to preselect; the user can change it.
     * @param parent The dialog's parent.
     */
    SuCppNewFileDialog(SuCppNewFile::Kind kind, const QString& directory, QWidget* parent = nullptr);

    /// The class name (Class) or file name (Header/Source) the user typed.
    QString name() const;

    /// The namespace typed for a class; empty for the file kinds or when the field is blank.
    QString namespaceName() const;

    /// The target directory; guaranteed to be an existing directory when the dialog is accepted.
    QString directory() const;

private:
    void updatePreview();
    void browseForDirectory();

    SuCppNewFile::Kind mKind;
    QLineEdit* mNameEdit { nullptr };
    QLineEdit* mNamespaceEdit { nullptr };
    QLineEdit* mDirectoryEdit { nullptr };
    QLabel* mPreviewLabel { nullptr };
    QLabel* mErrorLabel { nullptr };
    QPushButton* mOkButton { nullptr };
};

QT_END_NAMESPACE
