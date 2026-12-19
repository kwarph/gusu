// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugLaunchDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QWidget>

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String LastLaunchKey { "gusu/debug/launch" };

QString environmentText(const QMap<QString, QString>& environment)
{
    QStringList lines;
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
    {
        lines.append(QStringLiteral("%1=%2").arg(it.key(), it.value()));
    }
    return lines.join(QLatin1Char { '\n' });
}

QMap<QString, QString> parseEnvironmentText(const QString& text)
{
    QMap<QString, QString> environment;
    for (const QString& raw : text.split(QLatin1Char { '\n' }))
    {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char { '#' }))
        {
            continue;
        }
        const int equal = line.indexOf(QLatin1Char { '=' });
        if (equal <= 0)
        {
            continue;
        }
        environment.insert(line.left(equal).trimmed(), line.mid(equal + 1));
    }
    return environment;
}
} // namespace

class SuDebugLaunchDialogPrivate
{
public:
    explicit SuDebugLaunchDialogPrivate(SuDebugLaunchDialog* owner);

    void buildUi();
    void load();
    void save() const;
    bool parseEnvironment(QMap<QString, QString>* environment, QString* error) const;

public:
    SuDebugLaunchDialog* owner { nullptr };
    QLineEdit* program { nullptr };
    QLineEdit* arguments { nullptr };
    QLineEdit* workingDirectory { nullptr };
    QPlainTextEdit* environment { nullptr };
    QCheckBox* stopAtMain { nullptr };
    QCheckBox* stopOnEntry { nullptr };
    QDialogButtonBox* buttons { nullptr };
};

SuDebugLaunchDialogPrivate::SuDebugLaunchDialogPrivate(SuDebugLaunchDialog* owner) :
    owner(owner)
{
}

void SuDebugLaunchDialogPrivate::buildUi()
{
    owner->setWindowTitle(SuDebugLaunchDialog::tr("Debug Configuration"));
    owner->setMinimumWidth(560);

    auto* layout = new QVBoxLayout { owner };
    auto* form = new QFormLayout;

    program = new QLineEdit { owner };
    program->setObjectName(QStringLiteral("debugProgram"));
    auto* programRow = new QWidget { owner };
    auto* programLayout = new QHBoxLayout { programRow };
    programLayout->setContentsMargins(0, 0, 0, 0);
    programLayout->addWidget(program, 1);
    auto* browseProgram = new QPushButton { SuDebugLaunchDialog::tr("Browse..."), owner };
    browseProgram->setObjectName(QStringLiteral("debugBrowseProgram"));
    programLayout->addWidget(browseProgram);
    form->addRow(SuDebugLaunchDialog::tr("Program:"), programRow);

    arguments = new QLineEdit { owner };
    arguments->setObjectName(QStringLiteral("debugArguments"));
    arguments->setPlaceholderText(SuDebugLaunchDialog::tr("Arguments, shell-like quoting"));
    form->addRow(SuDebugLaunchDialog::tr("Arguments:"), arguments);

    workingDirectory = new QLineEdit { owner };
    workingDirectory->setObjectName(QStringLiteral("debugWorkingDirectory"));
    auto* directoryRow = new QWidget { owner };
    auto* directoryLayout = new QHBoxLayout { directoryRow };
    directoryLayout->setContentsMargins(0, 0, 0, 0);
    directoryLayout->addWidget(workingDirectory, 1);
    auto* browseDirectory = new QPushButton { SuDebugLaunchDialog::tr("Browse..."), owner };
    browseDirectory->setObjectName(QStringLiteral("debugBrowseWorkingDirectory"));
    directoryLayout->addWidget(browseDirectory);
    form->addRow(SuDebugLaunchDialog::tr("Working directory:"), directoryRow);

    environment = new QPlainTextEdit { owner };
    environment->setObjectName(QStringLiteral("debugEnvironment"));
    environment->setPlaceholderText(SuDebugLaunchDialog::tr("KEY=VALUE, one per line"));
    environment->setMaximumHeight(110);
    form->addRow(SuDebugLaunchDialog::tr("Environment:"), environment);

    stopAtMain = new QCheckBox { SuDebugLaunchDialog::tr("Stop at main() (first user line)"), owner };
    stopAtMain->setObjectName(QStringLiteral("debugStopAtMain"));
    stopAtMain->setChecked(true);
    stopAtMain->setToolTip(SuDebugLaunchDialog::tr("User breakpoints executed before main still stop first."));
    form->addRow(QString {}, stopAtMain);

    stopOnEntry = new QCheckBox { SuDebugLaunchDialog::tr("Stop at program entry (before main)"), owner };
    stopOnEntry->setObjectName(QStringLiteral("debugStopOnEntry"));
    stopOnEntry->setChecked(false);
    form->addRow(QString {}, stopOnEntry);

    layout->addLayout(form);

    buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, owner };
    layout->addWidget(buttons);

    QObject::connect(buttons, &QDialogButtonBox::accepted, owner, &SuDebugLaunchDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, owner, &SuDebugLaunchDialog::reject);
    QObject::connect(browseProgram, &QPushButton::clicked, owner, [this]()
    {
        const QString path = QFileDialog::getOpenFileName(owner, SuDebugLaunchDialog::tr("Debug Executable"),
                                                          program->text(), SuDebugLaunchDialog::tr("All Files (*)"));
        if (!path.isEmpty())
        {
            program->setText(path);
            if (workingDirectory->text().isEmpty())
            {
                workingDirectory->setText(QFileInfo { path }.absolutePath());
            }
        }
    });
    QObject::connect(browseDirectory, &QPushButton::clicked, owner, [this]()
    {
        const QString directory = QFileDialog::getExistingDirectory(owner, SuDebugLaunchDialog::tr("Working Directory"),
                                                                    workingDirectory->text());
        if (!directory.isEmpty())
        {
            workingDirectory->setText(directory);
        }
    });
}

void SuDebugLaunchDialogPrivate::load()
{
    owner->setRequest(SuDebugLaunchDialog::lastRequest());
}

void SuDebugLaunchDialogPrivate::save() const
{
    SuDebugLaunchDialog::saveRequest(owner->request());
}

SuDebugLaunchRequest SuDebugLaunchDialog::lastRequest()
{
    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.stopAtMain = true;

    const QSettings settings = QcwSettings::get();
    const QByteArray stored = settings.value(LastLaunchKey).toByteArray();
    if (stored.isEmpty())
    {
        return request;
    }
    const QJsonObject object = QJsonDocument::fromJson(stored).object();
    request.program = object.value(QStringLiteral("program")).toString();
    request.arguments = QProcess::splitCommand(object.value(QStringLiteral("arguments")).toString());
    request.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
    request.environment = parseEnvironmentText(object.value(QStringLiteral("environment")).toString());
    if (object.contains(QStringLiteral("stopAtMain")))
    {
        request.stopAtMain = object.value(QStringLiteral("stopAtMain")).toBool(true);
        request.stopOnEntry = object.value(QStringLiteral("stopOnEntry")).toBool(false);
    }
    return request;
}

void SuDebugLaunchDialog::saveRequest(const SuDebugLaunchRequest& request)
{
    QJsonObject object;
    object.insert(QStringLiteral("program"), request.program);
    object.insert(QStringLiteral("arguments"), request.arguments.join(QLatin1Char { ' ' }));
    object.insert(QStringLiteral("workingDirectory"), request.workingDirectory);
    object.insert(QStringLiteral("environment"), environmentText(request.environment));
    object.insert(QStringLiteral("stopAtMain"), request.stopAtMain);
    object.insert(QStringLiteral("stopOnEntry"), request.stopOnEntry);
    QSettings settings = QcwSettings::get();
    settings.setValue(LastLaunchKey, QJsonDocument { object }.toJson(QJsonDocument::Compact));
}

bool SuDebugLaunchDialogPrivate::parseEnvironment(QMap<QString, QString>* parsed, QString* error) const
{
    const QStringList lines = environment->toPlainText().split(QLatin1Char { '\n' });
    for (const QString& raw : lines)
    {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char { '#' }))
        {
            continue;
        }
        const int equal = line.indexOf(QLatin1Char { '=' });
        if (equal <= 0)
        {
            if (error)
            {
                *error = SuDebugLaunchDialog::tr("Environment lines must be KEY=VALUE: %1").arg(line);
            }
            return false;
        }
        parsed->insert(line.left(equal).trimmed(), line.mid(equal + 1));
    }
    return true;
}

SuDebugLaunchDialog::SuDebugLaunchDialog(QWidget* parent) :
    QDialog { parent }, impl { new SuDebugLaunchDialogPrivate { this } }
{
    impl->buildUi();
    impl->load();
}

SuDebugLaunchDialog::~SuDebugLaunchDialog()
{
    delete impl;
    impl = nullptr;
}

SuDebugLaunchRequest SuDebugLaunchDialog::request() const
{
    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = impl->program->text().trimmed();
    request.arguments = QProcess::splitCommand(impl->arguments->text());
    request.workingDirectory = impl->workingDirectory->text().trimmed();
    request.stopAtMain = impl->stopAtMain->isChecked();
    request.stopOnEntry = impl->stopOnEntry->isChecked();
    impl->parseEnvironment(&request.environment, nullptr);
    return request;
}

void SuDebugLaunchDialog::setRequest(const SuDebugLaunchRequest& request)
{
    impl->program->setText(request.program);
    impl->arguments->setText(request.arguments.join(QLatin1Char { ' ' }));
    impl->workingDirectory->setText(request.workingDirectory);
    impl->environment->setPlainText(environmentText(request.environment));
    impl->stopAtMain->setChecked(request.stopAtMain);
    impl->stopOnEntry->setChecked(request.stopOnEntry);
}

void SuDebugLaunchDialog::accept()
{
    if (impl->program->text().trimmed().isEmpty())
    {
        QMessageBox::warning(this, tr("Debug Configuration"), tr("Choose a program to debug."));
        return;
    }
    QString error;
    QMap<QString, QString> environment;
    if (!impl->parseEnvironment(&environment, &error))
    {
        QMessageBox::warning(this, tr("Debug Configuration"), error);
        return;
    }
    impl->save();
    QDialog::accept();
}

QT_END_NAMESPACE
