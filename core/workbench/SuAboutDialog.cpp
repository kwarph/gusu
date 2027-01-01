// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuAboutDialog.h"

#include "SuHelp.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProductInfo.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QStringList>
#include <QSysInfo>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QtGlobal>

#include <QcwPlugin.h>
#include <QcwPluginManager.h>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

QString applicationTitle()
{
    const QString display = QApplication::applicationDisplayName();
    if (!display.isEmpty())
    {
        return display;
    }
    const QString name = QApplication::applicationName();
    return name.isEmpty() ? QStringLiteral("gusu") : name;
}

QString qtVersionText()
{
    const QString runtime = QString::fromLatin1(qVersion());
    const QString built = QStringLiteral(QT_VERSION_STR);
    if (runtime == built)
    {
        return QStringLiteral("Qt %1").arg(runtime);
    }
    return QCoreApplication::translate("SuAboutDialog", "Qt %1 (built with %2)").arg(runtime, built);
}

QString pluginTooltip(const QcwPlugin* plugin)
{
    if (!plugin)
    {
        return {};
    }
    QStringList lines;
    if (!plugin->description().isEmpty())
    {
        lines.append(plugin->description());
    }
    if (!plugin->details().isEmpty())
    {
        lines.append(plugin->details());
    }
    if (!plugin->updateTime().isEmpty())
    {
        lines.append(QCoreApplication::translate("SuAboutDialog", "Updated: %1").arg(plugin->updateTime()));
    }
    return lines.join(QLatin1Char { '\n' });
}

} // namespace

SuAboutDialog::SuAboutDialog(QWidget* parent, Tab initialTab) :
    QDialog { parent }
{
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowIcon(QIcon { QStringLiteral(":/gusu/icons/gusu.svg") });
    setWindowTitle(tr("About %1").arg(applicationTitle()));
    resize(640, 520);

    mTabs = new QTabWidget { this };
    mTabs->setObjectName(QStringLiteral("aboutTabs"));
    mTabs->addTab(createAboutPage(), tr("About"));
    mTabs->addTab(createPluginsPage(), tr("Plugins"));
    mTabs->setCurrentIndex(initialTab == Tab::Plugins ? 1 : 0);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Close, this };
    buttons->setObjectName(QStringLiteral("aboutButtonBox"));
    auto* manualButton = buttons->addButton(tr("User Manual"), QDialogButtonBox::HelpRole);
    manualButton->setObjectName(QStringLiteral("aboutUserManualButton"));
    manualButton->setIcon(SuIcons::icon(SuIconNames::HelpManual));
    auto* copyButton = buttons->addButton(tr("Copy Version Info"), QDialogButtonBox::ActionRole);
    copyButton->setObjectName(QStringLiteral("aboutCopyButton"));
    copyButton->setIcon(SuIcons::icon(SuIconNames::Copy));

    connect(manualButton, &QPushButton::clicked, this, [this]()
    {
        SuHelp::openUserManual(this);
    });
    connect(copyButton, &QPushButton::clicked, this, [this]()
    {
        if (QClipboard* clipboard = QApplication::clipboard())
        {
            clipboard->setText(versionInfoText());
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);
    layout->addWidget(mTabs, 1);
    layout->addWidget(buttons);
}

QTabWidget* SuAboutDialog::tabs() const
{
    return mTabs;
}

QWidget* SuAboutDialog::createAboutPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout { page };
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(16);

    auto* header = new QHBoxLayout;
    header->setSpacing(16);
    auto* iconLabel = new QLabel { page };
    iconLabel->setObjectName(QStringLiteral("aboutIcon"));
    iconLabel->setPixmap(QIcon { QStringLiteral(":/gusu/icons/gusu.svg") }.pixmap(64, 64));
    header->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* titleLayout = new QVBoxLayout;
    titleLayout->setSpacing(2);
    auto* nameLabel = new QLabel { applicationTitle(), page };
    nameLabel->setObjectName(QStringLiteral("aboutApplicationName"));
    QFont nameFont = nameLabel->font();
    nameFont.setBold(true);
    nameFont.setPointSize(nameFont.pointSize() + 10);
    nameLabel->setFont(nameFont);
    titleLayout->addWidget(nameLabel);

    const QString applicationVersion = QApplication::applicationVersion();
    auto* versionLabel =
        new QLabel { applicationVersion.isEmpty() ? tr("Version not set") : tr("Version %1").arg(applicationVersion),
                     page };
    versionLabel->setObjectName(QStringLiteral("aboutVersion"));
    titleLayout->addWidget(versionLabel);

    const QString language = SuProduct::info().language.isEmpty() ? applicationTitle() : SuProduct::info().language;
    auto* tagline = new QLabel { tr("A native desktop IDE for %1, built with Qt %2 Widgets and "
                                    "the <a href=\"https://github.com/kwarph/qcw\">QCW workbench</a>.")
                                     .arg(language, QString::number(QT_VERSION_MAJOR)),
                                 page };
    tagline->setObjectName(QStringLiteral("aboutTagline"));
    tagline->setWordWrap(true);
    tagline->setTextFormat(Qt::RichText);
    tagline->setTextInteractionFlags(Qt::TextBrowserInteraction);
    tagline->setOpenExternalLinks(true);
    titleLayout->addSpacing(6);
    titleLayout->addWidget(tagline);
    header->addLayout(titleLayout, 1);
    layout->addLayout(header);

    auto* details = new QGridLayout;
    details->setHorizontalSpacing(16);
    details->setVerticalSpacing(6);
    details->setColumnStretch(1, 1);
    const auto addDetail =
        [page, details](int row, const QString& label, const QString& value, const QString& valueObjectName)
    {
        auto* labelWidget = new QLabel { label + QLatin1Char { ':' }, page };
        labelWidget->setAlignment(Qt::AlignRight | Qt::AlignTop);
        auto* valueWidget = new QLabel { value, page };
        valueWidget->setObjectName(valueObjectName);
        valueWidget->setTextInteractionFlags(Qt::TextSelectableByMouse);
        valueWidget->setWordWrap(true);
        details->addWidget(labelWidget, row, 0);
        details->addWidget(valueWidget, row, 1);
    };

    addDetail(0, tr("Qt"), qtVersionText(), QStringLiteral("aboutQtValue"));
    addDetail(1, tr("Platform"), QSysInfo::prettyProductName(), QStringLiteral("aboutPlatformValue"));
    addDetail(2, tr("License"), tr("BSD 3-Clause"), QStringLiteral("aboutLicenseValue"));
    layout->addLayout(details);

    const QString projectUrl = SuHelp::projectUrl().toString();
    auto* repository = new QLabel { QStringLiteral("<a href=\"%1\">%2</a>").arg(projectUrl, projectUrl), page };
    repository->setObjectName(QStringLiteral("aboutRepositoryValue"));
    repository->setTextFormat(Qt::RichText);
    repository->setTextInteractionFlags(Qt::TextBrowserInteraction);
    repository->setOpenExternalLinks(true);
    auto* repositoryLabel = new QLabel { tr("Repository:"), page };
    repositoryLabel->setAlignment(Qt::AlignRight | Qt::AlignTop);
    details->addWidget(repositoryLabel, 3, 0);
    details->addWidget(repository, 3, 1);

    auto* copyright = new QLabel { tr("Copyright %1 Cheng Lei. gusu is distributed under the BSD 3-Clause "
                                      "License.")
                                       .arg(QChar(0x00A9)),
                                   page };
    copyright->setObjectName(QStringLiteral("aboutCopyright"));
    copyright->setWordWrap(true);
    layout->addWidget(copyright);
    layout->addStretch(1);
    return page;
}

QWidget* SuAboutDialog::createPluginsPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout { page };
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);

    const QList<QcwPlugin*> plugins = pluginManager->allPlugins();
    auto* summary = new QLabel { tr("Loaded plugins: %1").arg(plugins.size()), page };
    summary->setObjectName(QStringLiteral("aboutPluginsCount"));
    layout->addWidget(summary);

    auto* tree = new QTreeWidget { page };
    tree->setObjectName(QStringLiteral("aboutPluginsTree"));
    tree->setColumnCount(3);
    tree->setHeaderLabels({ tr("Plugin"), tr("Version"), tr("Provider") });
    tree->setRootIsDecorated(true);
    tree->setUniformRowHeights(true);
    tree->setAlternatingRowColors(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);

    QMap<QString, QList<QcwPlugin*>> categories;
    for (QcwPlugin* plugin : plugins)
    {
        if (plugin)
        {
            categories[plugin->category()].append(plugin);
        }
    }
    QStringList categoryNames = categories.keys();
    categoryNames.sort(Qt::CaseInsensitive);
    for (const QString& category : categoryNames)
    {
        auto* categoryItem = new QTreeWidgetItem { tree };
        categoryItem->setText(0, category);
        categoryItem->setFirstColumnSpanned(true);
        QFont categoryFont = categoryItem->font(0);
        categoryFont.setBold(true);
        categoryItem->setFont(0, categoryFont);

        QList<QcwPlugin*> list = categories.value(category);
        std::sort(list.begin(), list.end(), [](QcwPlugin* left, QcwPlugin* right)
        {
            return left->type() < right->type();
        });
        for (QcwPlugin* plugin : list)
        {
            auto* item =
                new QTreeWidgetItem { categoryItem, { plugin->type(), plugin->version(), plugin->provider() } };
            const QString tooltip = pluginTooltip(plugin);
            if (!tooltip.isEmpty())
            {
                item->setToolTip(0, tooltip);
            }
        }
        categoryItem->setExpanded(true);
    }
    if (categoryNames.isEmpty())
    {
        auto* item = new QTreeWidgetItem { tree };
        item->setText(0, tr("No plugins loaded"));
        item->setFirstColumnSpanned(true);
    }
    layout->addWidget(tree, 1);
    return page;
}

QString SuAboutDialog::versionInfoText() const
{
    QStringList lines;
    lines.append(applicationTitle());
    const QString version = QApplication::applicationVersion();
    if (!version.isEmpty())
    {
        lines.append(tr("Version %1").arg(version));
    }
    lines.append(qtVersionText());
    lines.append(tr("Platform: %1").arg(QSysInfo::prettyProductName()));
    lines.append(tr("License: BSD 3-Clause"));
    lines.append(tr("Repository: %1").arg(SuHelp::projectUrl().toString()));
    return lines.join(QLatin1Char { '\n' });
}

QT_END_NAMESPACE
