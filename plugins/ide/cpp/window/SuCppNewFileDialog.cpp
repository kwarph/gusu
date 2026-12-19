// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppNewFileDialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuCppNewFileDialog::SuCppNewFileDialog(SuCppNewFile::Kind kind, const QString& directory, QWidget* parent) :
    QDialog { parent }, mKind { kind }
{
    const bool isClass = kind == SuCppNewFile::Kind::Class;

    setWindowTitle(isClass ? tr("New C++ Class")
                           : kind == SuCppNewFile::Kind::Header ? tr("New C/C++ Header File")
                                                                : tr("New C/C++ Source File"));
    setModal(true);

    auto* layout = new QVBoxLayout { this };

    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    mNameEdit = new QLineEdit { isClass ? QStringLiteral("MyClass") : QStringLiteral("untitled"), this };
    mNameEdit->setObjectName(QStringLiteral("newCppFileName"));
    mNameEdit->setPlaceholderText(isClass ? tr("Class name") : tr("File name"));
    mNameEdit->selectAll();
    form->addRow(isClass ? tr("&Class name:") : tr("&File name:"), mNameEdit);

    if (isClass)
    {
        mNamespaceEdit = new QLineEdit { this };
        mNamespaceEdit->setObjectName(QStringLiteral("newCppNamespace"));
        mNamespaceEdit->setPlaceholderText(tr("None"));
        form->addRow(tr("&Namespace:"), mNamespaceEdit);
    }

    auto* directoryRow = new QHBoxLayout;
    mDirectoryEdit = new QLineEdit { directory, this };
    mDirectoryEdit->setObjectName(QStringLiteral("newCppFileDirectory"));
    auto* browse = new QPushButton { tr("&Browse..."), this };
    browse->setObjectName(QStringLiteral("newCppFileBrowse"));
    directoryRow->addWidget(mDirectoryEdit, 1);
    directoryRow->addWidget(browse);
    // A layout field gets no label from QFormLayout's buddy path, so the mnemonic needs a label
    // of its own; without it "&Directory:" keeps its ampersand and Alt+D goes nowhere.
    auto* directoryLabel = new QLabel { tr("&Directory:"), this };
    directoryLabel->setBuddy(mDirectoryEdit);
    form->addRow(directoryLabel, directoryRow);

    layout->addLayout(form);

    // The preview names the files the command will write, so the extension rule needs no
    // explaining and a wrong class name shows up before anything is created.
    mPreviewLabel = new QLabel { this };
    mPreviewLabel->setObjectName(QStringLiteral("newCppFilePreview"));
    mPreviewLabel->setWordWrap(true);
    layout->addWidget(mPreviewLabel);

    mErrorLabel = new QLabel { this };
    mErrorLabel->setObjectName(QStringLiteral("newCppFileError"));
    mErrorLabel->setWordWrap(true);
    layout->addWidget(mErrorLabel);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this };
    mOkButton = buttons->button(QDialogButtonBox::Ok);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browse, &QPushButton::clicked, this, &SuCppNewFileDialog::browseForDirectory);
    connect(mNameEdit, &QLineEdit::textChanged, this, &SuCppNewFileDialog::updatePreview);
    connect(mDirectoryEdit, &QLineEdit::textChanged, this, &SuCppNewFileDialog::updatePreview);

    updatePreview();
    mNameEdit->setFocus();
    resize(520, sizeHint().height());
}

QString SuCppNewFileDialog::name() const
{
    return mNameEdit->text().trimmed();
}

QString SuCppNewFileDialog::namespaceName() const
{
    return mNamespaceEdit ? mNamespaceEdit->text().trimmed() : QString {};
}

QString SuCppNewFileDialog::directory() const
{
    return mDirectoryEdit->text().trimmed();
}

void SuCppNewFileDialog::updatePreview()
{
    const bool isClass = mKind == SuCppNewFile::Kind::Class;
    const QStringList names = SuCppNewFile::fileNames(mKind, name());

    QString error;
    if (name().isEmpty())
    {
        error = isClass ? tr("Enter a class name.") : tr("Enter a file name.");
    }
    else if (names.isEmpty())
    {
        error = isClass ? tr("A class name must be a C++ identifier and not a keyword.")
                        : tr("The file name cannot contain a path separator or a colon.");
    }
    else if (!QFileInfo { directory() }.isDir())
    {
        error = tr("Choose an existing directory.");
    }

    mErrorLabel->setText(error);
    if (names.isEmpty())
    {
        mPreviewLabel->clear();
    }
    else
    {
        mPreviewLabel->setText(tr("Creates: %1").arg(names.join(QStringLiteral(", "))));
    }

    mOkButton->setEnabled(error.isEmpty());
}

void SuCppNewFileDialog::browseForDirectory()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, tr("Select Target Directory"), directory());
    if (!chosen.isEmpty())
    {
        mDirectoryEdit->setText(chosen);
    }
}

QT_END_NAMESPACE
