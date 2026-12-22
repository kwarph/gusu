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
    SuPreferencesPage { parent },
    mGroup { std::move(group) },
    mTitle { std::move(title) },
    mDescription { std::move(description) }
{
    mDescriptionLabel = new QLabel { this };
    mDescriptionLabel->setObjectName(QStringLiteral("preferencesOverviewDescription"));
    mDescriptionLabel->setTextFormat(Qt::PlainText);
    mDescriptionLabel->setWordWrap(true);

    mLinkLabel = new QLabel { this };
    mLinkLabel->setObjectName(QStringLiteral("preferencesOverviewLinks"));
    mLinkLabel->setTextFormat(Qt::RichText);
    mLinkLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    mLinkLabel->setOpenExternalLinks(false);
    mLinkLabel->setFocusPolicy(Qt::StrongFocus);
    // The tree path above already names the page; indent the children so they read as its
    // contents instead of as another top-level block.
    mLinkLabel->setContentsMargins(16, 0, 0, 0);
    connect(mLinkLabel, &QLabel::linkActivated, this, &SuPreferencesOverviewPage::activateGroup);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(mDescriptionLabel);
    layout->addWidget(mLinkLabel);
    layout->addStretch(1);

    setOverview(mTitle, mDescription, children);
}

void SuPreferencesOverviewPage::setOverview(const QString& title,
                                            const QString& description,
                                            const QList<QPair<QString, QString>>& children)
{
    mTitle = title;
    mDescription = description;
    mDescriptionLabel->setText(description);

    QStringList childLabels;
    QString links;
    for (const auto& [groupPath, label] : children)
    {
        childLabels.append(label);
        links += QStringLiteral("<p style=\"margin:3px 0\"><a href=\"%1\">%2</a></p>")
                     .arg(groupPath.toHtmlEscaped(), label.toHtmlEscaped());
    }
    if (links.isEmpty())
    {
        links = QStringLiteral("<p>%1</p>").arg(tr("No pages."));
    }
    mChildLabels = childLabels;
    mLinkLabel->setText(links);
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
