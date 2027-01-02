// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWorkbench.h"

#include "SuAppIcon.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"
#include "SuWorkspaceLock.h"
#include "SuWorkspacePaths.h"
#include "SuWorkspaceSettings.h"
#include "SuGlobalPreferencesPage.h"
#include "SuPreferenceCategories.h"
#include "SuProjectManager.h"
#include "SuServices.h"

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>
#include <QcwServiceRegistry.h>
#include <QcwTranslations.h>
#include <QcwPathUtils.h>
#include <QcwPluginManager.h>
#include <QcwResourcePaths.h>

#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QLabel>
#include <QFrame>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QCommandLineParser>
#include <QApplication>
#include <QCoreApplication>

QT_BEGIN_NAMESPACE

class SuWorkspaceDialog : public QDialog
{
    Q_DECLARE_TR_FUNCTIONS(SuWorkspaceDialog)
public:
    explicit SuWorkspaceDialog(QWidget* parent = nullptr);

    QString workspace() const
    {
        return mWorkspace;
    }

    bool askAtStartup() const
    {
        return mAskAtStartup;
    }

    std::unique_ptr<SuWorkspaceLock> takeLock()
    {
        return std::move(mLock);
    }

private:
    void updateAcceptState();
    bool checkWorkspaceAvailable(const QString& name, QString* error) const;

private:
    QString mWorkspace;
    bool mAskAtStartup { false };
    QComboBox* mComboBox { nullptr };
    QCheckBox* mCheckBox { nullptr };
    QLabel* mStatusLabel { nullptr };
    QDialogButtonBox* mButtons { nullptr };
    std::unique_ptr<SuWorkspaceLock> mLock;
};

// -----------------------------------------------------------------------------

class SuWorkbenchPrivate
{
public:
    explicit SuWorkbenchPrivate(SuWorkbench* interface);

    bool selectWorkspace(QString* workspace, QString* error, bool forceDialog, std::unique_ptr<SuWorkspaceLock>* lock);
    bool chooseWorkspaceInteractively(QString* workspace, QString* error, std::unique_ptr<SuWorkspaceLock>* lock);
    void reportError(const QString& title, const QString& message, bool interactive);

    SuWindowCreator* windowCreator() const
    {
        return pluginManager->getPluginT<SuWindowCreator>(windowType);
    }

public:
    SuWorkbench* owner;
    QLatin1String windowType;
    QStringList pluginBuckets;
    QString applicationDescription;
    QString requestedWorkspace;
    QString workspace;
    std::unique_ptr<SuWorkspaceLock> workspaceLock;
    int exitCode { 1 };
};

// -----------------------------------------------------------------------------

SuWorkbench::SuWorkbench(const SuProductInfo& product,
                         const QLatin1String& mainWindowType,
                         const QStringList& pluginBuckets) :
    impl { new SuWorkbenchPrivate { this } }
{
    SuProduct::setInfo(product);
    SuAppIcon::applyToApplication();
    impl->windowType = mainWindowType;
    impl->pluginBuckets = pluginBuckets;
}

SuWorkbench::~SuWorkbench()
{
    delete impl;
    SuServices::shutdown();
}

void SuWorkbench::setRequestedWorkspace(const QString& workspaceName)
{
    impl->requestedWorkspace = workspaceName;
}

int SuWorkbench::exitCode() const
{
    return impl->exitCode;
}

bool SuWorkbench::processCommandLineArguments()
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QApplication::applicationDisplayName());
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption workspaceOption { QStringLiteral("workspace"),
                                         QStringLiteral("Open the named workspace instead of asking."),
                                         QStringLiteral("name") };
    parser.addOption(workspaceOption);

    // process() handles --help, --help-all and --version, including the generic Qt options,
    // and terminates for those options. It also rejects unknown options.
    parser.process(*QApplication::instance());

    if (parser.isSet(workspaceOption))
    {
        setRequestedWorkspace(parser.value(workspaceOption));
    }

    return true;
}

bool SuWorkbench::setConfigDirectory()
{
    const bool explicitWorkspace = !impl->requestedWorkspace.isEmpty();
    bool forceDialog = false;

    while (true)
    {
        QString workspace;
        QString error;
        std::unique_ptr<SuWorkspaceLock> lock;
        if (!impl->selectWorkspace(&workspace, &error, forceDialog, &lock))
        {
            if (!error.isEmpty())
            {
                impl->reportError(tr("Workspace"), error, !explicitWorkspace);
            }
            return false;
        }

        // The dialog takes the lock before it accepts, so a workspace that became busy while
        // the dialog was open cannot slip through. Starting from the last workspace has no
        // dialog; that path still needs the explicit "choose another" prompt.
        if (!lock)
        {
            lock = std::make_unique<SuWorkspaceLock>(SuWorkspacePaths::pathFor(workspace));
            if (!lock->tryLock(&error))
            {
                if (explicitWorkspace)
                {
                    impl->reportError(tr("Workspace in use"), error, false);
                    impl->exitCode = 2;
                    return false;
                }

                QMessageBox box { QMessageBox::Warning, tr("Workspace in use"), error, QMessageBox::NoButton };
                QAbstractButton* choose = box.addButton(tr("Choose Another Workspace"), QMessageBox::AcceptRole);
                box.addButton(tr("Quit"), QMessageBox::RejectRole);
                box.exec();
                if (box.clickedButton() != choose)
                {
                    impl->exitCode = 0;
                    return false;
                }

                forceDialog = true;
                continue;
            }
        }

        if (!QcwAppDirectories::setConfigDirectory(SuWorkspacePaths::pathFor(workspace)))
        {
            impl->reportError(tr("Workspace"), tr("Cannot prepare the workspace configuration directory."),
                              !explicitWorkspace);
            impl->exitCode = 1;
            return false;
        }

        impl->workspace = workspace;
        impl->workspaceLock = std::move(lock);
        SuWorkspaceSettings::setLastWorkspace(workspace);
        return true;
    }
}

void SuWorkbench::configureResourcePaths(QcwResourcePaths& paths)
{
    paths.setComponent(QStringLiteral("gusu"));
    paths.setPluginBuckets(impl->pluginBuckets);

#if defined(Q_OS_MACOS)
    // A packaged app bundle keeps its product resources inside Contents/. The build-tree bundle
    // does not populate those directories and keeps the prefix derived from the bin directory.
    const QDir applicationDirectory(QCoreApplication::applicationDirPath());
    if (applicationDirectory.dirName() == QLatin1String("MacOS"))
    {
        const QDir contentsDirectory(applicationDirectory.absoluteFilePath(QStringLiteral("..")));
        if (contentsDirectory.dirName() == QLatin1String("Contents") &&
            (QFileInfo::exists(contentsDirectory.absoluteFilePath(QStringLiteral("share/gusu/themes"))) ||
             QFileInfo::exists(contentsDirectory.absoluteFilePath(QStringLiteral("lib/gusu/plugins")))))
        {
            paths.setPrefix(contentsDirectory.absolutePath());
        }
    }
#endif

    QcwTranslations::registerCatalogBase(QStringLiteral("gusu"));
}

void SuWorkbench::retranslateGlobalActions()
{
    QcwWorkbench::retranslateGlobalActions();

    // Category labels and overview pages are registered strings, like commands: re-declare
    // them before Qt delivers the language change to the preferences widgets that display them.
    registerGusuPreferenceCategories();
    registerGusuPreferenceOverviews();
}

QcwWindow* SuWorkbench::createWindow()
{
    QcwWindow* window { nullptr };
    if (auto windowCreator = impl->windowCreator())
    {
        window = windowCreator->create();
        if (window)
        {
            window->resize(1280, 800);
        }
    }
    return window;
}

bool SuWorkbench::preStart()
{
    if (!QcwWorkbench::preStart())
    {
        return false;
    }

    if (!impl->windowCreator())
    {
        impl->reportError(tr("Cannot Create Window"),
                          tr("Window creator '%1' not found. Cannot create window.").arg(impl->windowType), true);
        impl->exitCode = 1;
        return false;
    }

    if (impl->workspace.isEmpty())
    {
        impl->reportError(tr("Workspace"), tr("No workspace has been selected."), false);
        impl->exitCode = 1;
        return false;
    }

    QString error;
    if (!projectManager->initialize(impl->workspace, &error))
    {
        impl->reportError(tr("Workspace"), error, false);
        impl->exitCode = 1;
        return false;
    }

    if (QString serviceError; !SuServices::startEager(&serviceError))
    {
        impl->reportError(tr("Services"), serviceError, true);
        impl->exitCode = 1;
        return false;
    }

    registerGusuPreferenceCategories();

    if (!preferencesManager->getPage(QStringLiteral("global")))
    {
        auto* page = new SuGlobalPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    impl->exitCode = 0;
    return true;
}

bool SuWorkbench::postStart()
{
    if (!QcwWorkbench::postStart())
    {
        return false;
    }

    // QCW registers its built-in pages (Appearance, Notifications, Key Bindings) after
    // preStart(), so the overviews have to wait until all pages exist. Registering them here
    // also keeps a real page from being refused because an overview already owns its group.
    registerGusuPreferenceOverviews();
    return true;
}

QLatin1String SuWorkbench::mainWindowType() const
{
    return impl->windowType;
}

// -----------------------------------------------------------------------------

SuWorkspaceDialog::SuWorkspaceDialog(QWidget* parent) :
    QDialog { parent }
{
    resize(600, 280);

    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setObjectName("mainLayout");
    mainLayout->setContentsMargins(0, 0, 0, 0);
    auto vLayout1 = new QVBoxLayout();
    vLayout1->setObjectName("vLayout1");
    vLayout1->setContentsMargins(9, 9, 9, 9);
    auto headerLabel = new QLabel(this);
    headerLabel->setObjectName("headerLabel");
    QFont font;
    font.setBold(true);
    headerLabel->setFont(font);

    vLayout1->addWidget(headerLabel);

    auto descLabel = new QLabel(this);
    descLabel->setObjectName("descLabel");
    descLabel->setWordWrap(true);

    vLayout1->addWidget(descLabel);

    mainLayout->addLayout(vLayout1);

    auto line = new QFrame(this);
    line->setObjectName("line");
    line->setFrameShape(QFrame::Shape::HLine);
    line->setFrameShadow(QFrame::Shadow::Sunken);

    mainLayout->addWidget(line);

    auto vLayout2 = new QVBoxLayout();
    vLayout2->setObjectName("vLayout2");
    vLayout2->setContentsMargins(9, 9, 9, 9);
    auto formLayout = new QFormLayout();
    formLayout->setObjectName("formLayout");
    auto label = new QLabel(this);
    label->setObjectName("label");

    formLayout->setWidget(0, QFormLayout::ItemRole::LabelRole, label);

    mComboBox = new QComboBox(this);
    mComboBox->setObjectName("comboBox");
    QSizePolicy sizePolicy(QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Fixed);
    sizePolicy.setHorizontalStretch(0);
    sizePolicy.setVerticalStretch(0);
    sizePolicy.setHeightForWidth(mComboBox->sizePolicy().hasHeightForWidth());
    mComboBox->setSizePolicy(sizePolicy);
    mComboBox->setEditable(true);
    mComboBox->setPlaceholderText(tr("Workspace name"));

    formLayout->setWidget(0, QFormLayout::ItemRole::FieldRole, mComboBox);

    vLayout2->addLayout(formLayout);

    mCheckBox = new QCheckBox(this);
    mCheckBox->setObjectName("checkBox");
    mCheckBox->setText(tr("Ask me to choose a workspace at startup"));

    vLayout2->addWidget(mCheckBox);

    mStatusLabel = new QLabel(this);
    mStatusLabel->setObjectName("workspaceStatus");
    mStatusLabel->setWordWrap(true);
    mStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mStatusLabel->setStyleSheet(QStringLiteral("#workspaceStatus { color: #b00020; }"));
    mStatusLabel->hide();
    vLayout2->addWidget(mStatusLabel);

    auto spacer = new QSpacerItem(545, 20, QSizePolicy::Policy::Minimum, QSizePolicy::Policy::Expanding);

    vLayout2->addItem(spacer);

    mButtons = new QDialogButtonBox(this);
    mButtons->setObjectName("buttonBox");
    mButtons->setOrientation(Qt::Orientation::Horizontal);
    mButtons->setStandardButtons(QDialogButtonBox::StandardButton::Cancel | QDialogButtonBox::StandardButton::Ok);

    vLayout2->addWidget(mButtons);

    mainLayout->addLayout(vLayout2);

    setWindowTitle(tr("Select Workspace"));
    headerLabel->setText(tr("Create or select a workspace"));
    descLabel->setText(tr("A workspace is used to organize related projects together for easy project management. "
                          "Create a new workspace or select an existing one to start working."));
    label->setText(tr("Workspace:"));

    const QStringList names = SuWorkspacePaths::list();
    mComboBox->addItems(names);
    if (!names.isEmpty())
    {
        mComboBox->setCurrentIndex(0);
    }

    const QString last = SuWorkspaceSettings::lastWorkspace();
    if (!last.isEmpty())
    {
        const QFileInfo lastInfo { SuWorkspacePaths::pathFor(last) };
        if (lastInfo.exists() && lastInfo.isDir())
        {
            const int index = mComboBox->findText(last);
            if (index >= 0)
            {
                mComboBox->setCurrentIndex(index);
            }
            else
            {
                mComboBox->setEditText(last);
            }
        }
    }

    auto* completer = new QCompleter(names, mComboBox);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    mComboBox->setCompleter(completer);
    mCheckBox->setChecked(SuWorkspaceSettings::askAtStartup());

    connect(mComboBox, &QComboBox::currentTextChanged, this, [this](const QString&)
    {
        updateAcceptState();
    });

    connect(mButtons, &QDialogButtonBox::accepted, this, [this]()
    {
        const QString name = mComboBox->currentText().trimmed();
        QString reason;
        if (!checkWorkspaceAvailable(name, &reason))
        {
            updateAcceptState();
            return;
        }
        if (!SuWorkspacePaths::ensure(name, &reason))
        {
            mStatusLabel->setText(reason);
            mStatusLabel->show();
            mButtons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }

        auto lock = std::make_unique<SuWorkspaceLock>(SuWorkspacePaths::pathFor(name));
        if (!lock->tryLock(&reason))
        {
            mStatusLabel->setText(reason);
            mStatusLabel->show();
            mButtons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }

        mLock = std::move(lock);
        mWorkspace = name;
        mAskAtStartup = mCheckBox->isChecked();
        accept();
    });

    connect(mButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateAcceptState();
}

bool SuWorkspaceDialog::checkWorkspaceAvailable(const QString& name, QString* error) const
{
    if (!SuWorkspacePaths::isValidName(name, error))
    {
        return false;
    }

    const QFileInfo info { SuWorkspacePaths::pathFor(name) };
    if (!info.exists())
    {
        return true;
    }

    if (!info.isDir())
    {
        if (error)
        {
            *error = tr("The workspace path exists but is not a directory: %1").arg(SuWorkspacePaths::pathFor(name));
        }
        return false;
    }

    if (!QDir { info.absoluteFilePath() }.exists(QStringLiteral(".workspace")))
    {
        if (error)
        {
            *error = tr("The directory exists but is not a gusu workspace: %1").arg(info.absoluteFilePath());
        }
        return false;
    }

    SuWorkspaceLock probe { SuWorkspacePaths::pathFor(name) };
    if (!probe.tryLock(error))
    {
        return false;
    }

    probe.unlock();
    return true;
}

void SuWorkspaceDialog::updateAcceptState()
{
    const QString name = mComboBox->currentText().trimmed();
    if (name.isEmpty())
    {
        mButtons->button(QDialogButtonBox::Ok)->setEnabled(false);
        mStatusLabel->clear();
        mStatusLabel->hide();
        mComboBox->setToolTip(QString());
        return;
    }

    QString reason;
    const bool available = checkWorkspaceAvailable(name, &reason);
    mButtons->button(QDialogButtonBox::Ok)->setEnabled(available);
    mStatusLabel->setText(available ? QString() : reason);
    mStatusLabel->setVisible(!available);
    mComboBox->setToolTip(available ? QString() : reason);
}

// -----------------------------------------------------------------------------

SuWorkbenchPrivate::SuWorkbenchPrivate(SuWorkbench* interface) :
    owner { interface }
{
}

bool SuWorkbenchPrivate::selectWorkspace(QString* workspace,
                                         QString* error,
                                         bool forceDialog,
                                         std::unique_ptr<SuWorkspaceLock>* lock)
{
    if (lock)
    {
        lock->reset();
    }

    if (!forceDialog && !requestedWorkspace.isEmpty())
    {
        if (!SuWorkspacePaths::isValidName(requestedWorkspace, error) ||
            !SuWorkspacePaths::ensure(requestedWorkspace, error))
        {
            exitCode = 3;
            return false;
        }

        *workspace = requestedWorkspace;
        return true;
    }

    if (!forceDialog && !SuWorkspaceSettings::askAtStartup())
    {
        const QString last = SuWorkspaceSettings::lastWorkspace();
        if (!last.isEmpty() && SuWorkspacePaths::isValidName(last, nullptr))
        {
            const QFileInfo info { SuWorkspacePaths::pathFor(last) };
            if (info.exists() && info.isDir() && SuWorkspacePaths::ensure(last, error))
            {
                *workspace = last;
                return true;
            }
        }
    }

    return chooseWorkspaceInteractively(workspace, error, lock);
}

bool SuWorkbenchPrivate::chooseWorkspaceInteractively(QString* workspace,
                                                      QString* error,
                                                      std::unique_ptr<SuWorkspaceLock>* lock)
{
    SuWorkspaceDialog dialog;
    if (dialog.exec() != QDialog::Accepted)
    {
        exitCode = 0;
        if (error)
        {
            error->clear();
        }
        return false;
    }

    *workspace = dialog.workspace();
    if (lock)
    {
        *lock = dialog.takeLock();
    }

    if (!lock || !*lock || workspace->isEmpty())
    {
        if (error)
        {
            *error = SuWorkbench::tr("The workspace dialog did not return a locked workspace.");
        }
        exitCode = 1;
        return false;
    }

    SuWorkspaceSettings::setAskAtStartup(dialog.askAtStartup());
    if (error)
    {
        error->clear();
    }
    return true;
}

void SuWorkbenchPrivate::reportError(const QString& title, const QString& message, bool interactive)
{
    if (interactive)
    {
        QMessageBox::critical(nullptr, title, message);
        return;
    }

    qCritical().noquote() << title + QStringLiteral(":") << message;
}

QT_END_NAMESPACE
