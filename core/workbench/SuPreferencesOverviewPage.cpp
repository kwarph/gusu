// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPreferencesOverviewPage.h"

#include <QApplication>
#include <QLabel>
#include <QVBoxLayout>

#include <QcwPreferencesWidget.h>

#include <utility>

QT_BEGIN_NAMESPACE

SuPreferencesOverviewPage::SuPreferencesOverviewPage(
    QString group, QString title, QString description, QList<QPair<QString, QString>> children, QWidget* parent) :
    QcwPreferencesPage { parent },
    mGroup { std::move(group) },
    mTitle { std::move(title) },
    mDescription { std::move(description) }
{
    auto* descriptionLabel = new QLabel { mDescription, this };
    descriptionLabel->setObjectName(QStringLiteral("preferencesOverviewDescription"));
    descriptionLabel->setTextFormat(Qt::PlainText);
    descriptionLabel->setWordWrap(true);

    QString links;
    for (const auto& [groupPath, label] : children)
    {
        links += QStringLiteral("<p style=\"margin:3px 0\"><a href=\"%1\">%2</a></p>")
                     .arg(groupPath.toHtmlEscaped(), label.toHtmlEscaped());
        mChildLabels.append(label);
    }
    if (links.isEmpty())
    {
        links = QStringLiteral("<p>%1</p>").arg(tr("No pages."));
    }

    auto* linkLabel = new QLabel { this };
    linkLabel->setObjectName(QStringLiteral("preferencesOverviewLinks"));
    linkLabel->setTextFormat(Qt::RichText);
    linkLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    linkLabel->setOpenExternalLinks(false);
    linkLabel->setFocusPolicy(Qt::StrongFocus);
    // The tree path above already names the page; indent the children so they read as its
    // contents instead of as another top-level block.
    linkLabel->setContentsMargins(16, 0, 0, 0);
    linkLabel->setText(links);
    connect(linkLabel, &QLabel::linkActivated, this, &SuPreferencesOverviewPage::activateGroup);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(descriptionLabel);
    layout->addWidget(linkLabel);
    layout->addStretch(1);
}

QString SuPreferencesOverviewPage::settingsGroup() const
{
    return mGroup;
}

QString SuPreferencesOverviewPage::name() const
{
    return mTitle;
}

bool SuPreferencesOverviewPage::matchesFilter(const QString& filterText) const
{
    return QStringList { mTitle, mDescription, mChildLabels.join(QLatin1Char { ' ' }) }
        .join(QLatin1Char { ' ' })
        .contains(filterText, Qt::CaseInsensitive);
}

void SuPreferencesOverviewPage::restoreDefaults()
{
}

void SuPreferencesOverviewPage::loadSettings()
{
}

void SuPreferencesOverviewPage::activateGroup(const QString& group)
{
    // The page is shown below a QcwPreferencesWidget inside the preferences dialog. Using the
    // host window keeps the page unaware of how the dialog was created.
    QWidget* host = window();
    auto* preferences = qobject_cast<QcwPreferencesWidget*>(host);
    if (!preferences && host)
    {
        preferences = host->findChild<QcwPreferencesWidget*>();
    }
    if (!preferences)
    {
        preferences =
            QApplication::activeWindow() ? QApplication::activeWindow()->findChild<QcwPreferencesWidget*>() : nullptr;
    }
    if (preferences)
    {
        preferences->selectGroup(group);
    }
}

QT_END_NAMESPACE
