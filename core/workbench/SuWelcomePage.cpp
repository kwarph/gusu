// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWelcomePage.h"

#include "SuAppIcon.h"
#include "SuHelp.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProductInfo.h"
#include "SuWindow.h"
#include "SuWindowActionIds.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int RecentFileRowLimit = 10;
constexpr int MinimumRecentListHeight = 110;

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

QString labelWithoutMnemonic(QString text)
{
    text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    text.remove(QLatin1Char('&'));
    text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    return text;
}

QLabel* headingLabel(const QString& text, QWidget* parent)
{
    auto* label = new QLabel { text, parent };
    QFont font = label->font();
    font.setBold(true);
    if (font.pointSize() > 0)
    {
        font.setPointSize(font.pointSize() + 1);
    }
    label->setFont(font);
    return label;
}

QPushButton* createLinkButton(const QString& text, QWidget* parent)
{
    auto* button = new QPushButton { text, parent };
    button->setFlat(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumWidth(140);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    button->setStyleSheet(QStringLiteral("text-align: left;"));

    QPalette palette = button->palette();
    const QColor linkColor = palette.color(QPalette::Link);
    palette.setColor(QPalette::Active, QPalette::ButtonText, linkColor);
    palette.setColor(QPalette::Inactive, QPalette::ButtonText, linkColor);
    button->setPalette(palette);
    return button;
}

QString abbreviatedDirectory(const QString& path)
{
    const QString home = QDir::homePath();
    QString abbreviated = path;
    if (abbreviated == home)
    {
        abbreviated = QStringLiteral("~");
    }
    else if (abbreviated.startsWith(home + QLatin1Char('/')))
    {
        abbreviated = QStringLiteral("~") + abbreviated.mid(home.size());
    }
    return QDir::toNativeSeparators(abbreviated);
}

} // namespace

SuWelcomePage::SuWelcomePage(SuWindow* window, QWidget* parent) :
    QWidget { parent }, mWindow { window }
{
    setObjectName(QStringLiteral("sharedWelcomePage"));
    auto* outer = new QVBoxLayout { this };
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    buildUi();

    // Command handlers can change their enabled state after the page is built (for example
    // Find in Files needs a project). Keep the start links in step without polling.
    for (const QLatin1String commandId :
         { SuWindowActionIds::NewProjectCommand, SuWindowActionIds::OpenFileCommand, SuWindowActionIds::FindInFiles })
    {
        if (QAction* action = mWindow->commandAction(QString(commandId)))
        {
            connect(action, &QAction::changed, this, &SuWelcomePage::updateStartLinks, Qt::UniqueConnection);
        }
    }
}

void SuWelcomePage::retranslateUi()
{
    buildUi();
}

void SuWelcomePage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updateStartLinks();
    rebuildRecentFiles();
}

void SuWelcomePage::buildUi()
{
    delete mScrollArea;
    mScrollArea = nullptr;
    mRecentList = nullptr;
    mStartButtons.clear();

    mScrollArea = new QScrollArea { this };
    mScrollArea->setObjectName(QStringLiteral("welcomeScrollArea"));
    mScrollArea->setWidgetResizable(true);
    mScrollArea->setFrameShape(QFrame::NoFrame);
    mScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    mScrollArea->setBackgroundRole(QPalette::Window);

    auto* scrollContent = new QWidget { mScrollArea };
    scrollContent->setObjectName(QStringLiteral("welcomeScrollContent"));
    auto* centerRow = new QHBoxLayout { scrollContent };
    centerRow->setContentsMargins(0, 0, 0, 0);

    auto* body = new QWidget { scrollContent };
    body->setObjectName(QStringLiteral("welcomeBody"));
    body->setMaximumWidth(980);
    body->setMinimumWidth(480);
    body->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    centerRow->addStretch(1);
    centerRow->addWidget(body, 0);
    centerRow->addStretch(1);
    mScrollArea->setWidget(scrollContent);

    auto* bodyLayout = new QVBoxLayout { body };
    bodyLayout->setContentsMargins(20, 18, 20, 18);
    bodyLayout->setSpacing(18);

    auto* header = new QHBoxLayout;
    header->setSpacing(18);
    header->addStretch(1);
    auto* iconLabel = new QLabel { body };
    iconLabel->setObjectName(QStringLiteral("welcomeIcon"));
    iconLabel->setPixmap(SuAppIcon::icon().pixmap(72, 72));
    header->addWidget(iconLabel, 0, Qt::AlignVCenter);

    auto* titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(4);
    auto* title = new QLabel { tr("Welcome to %1").arg(applicationTitle()), body };
    title->setObjectName(QStringLiteral("welcomeTitle"));
    QFont titleFont = title->font();
    titleFont.setBold(true);
    if (titleFont.pointSize() > 0)
    {
        titleFont.setPointSize(titleFont.pointSize() + 8);
    }
    title->setFont(titleFont);
    title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    titleColumn->addWidget(title);

    QString summary = mWindow->welcomeSummary();
    if (summary.isEmpty())
    {
        const QString language = SuProduct::info().language;
        summary = language.isEmpty() ? tr("A native desktop IDE.") : tr("A native desktop IDE for %1.").arg(language);
    }
    auto* summaryLabel = new QLabel { summary, body };
    summaryLabel->setObjectName(QStringLiteral("welcomeSummary"));
    summaryLabel->setWordWrap(true);
    summaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    titleColumn->addWidget(summaryLabel);
    header->addLayout(titleColumn);
    header->addStretch(1);
    bodyLayout->addLayout(header);

    auto* columns = new QHBoxLayout;
    columns->setSpacing(16);

    auto* leftColumn = new QVBoxLayout;
    leftColumn->setSpacing(4);
    leftColumn->addWidget(headingLabel(tr("Quick Start"), body));
    const struct
    {
        QLatin1String command;
    } startLinks[] = {
        { SuWindowActionIds::NewProjectCommand },
        { SuWindowActionIds::OpenFileCommand },
        { SuWindowActionIds::FindInFiles },
    };
    for (const auto& link : startLinks)
    {
        QAction* action = mWindow->commandAction(QString(link.command));
        if (!action)
        {
            continue;
        }
        auto* button = createLinkButton(QString(), body);
        button->setObjectName(QStringLiteral("welcomeStartButton"));
        button->setProperty("gusuCommandId", QString(link.command));
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        mStartButtons.append(button);
        leftColumn->addWidget(button, 0, Qt::AlignLeft);
    }

    auto* recentColumn = new QVBoxLayout;
    recentColumn->setSpacing(8);
    recentColumn->addWidget(headingLabel(tr("Recent Files"), body));
    mRecentList = new QListWidget { body };
    mRecentList->setObjectName(QStringLiteral("welcomeRecentList"));
    mRecentList->setFrameShape(QFrame::StyledPanel);
    mRecentList->setSelectionMode(QAbstractItemView::SingleSelection);
    mRecentList->setTextElideMode(Qt::ElideRight);
    mRecentList->setIconSize(QSize(16, 16));
    mRecentList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    mRecentList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    mRecentList->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    mRecentList->setMinimumHeight(MinimumRecentListHeight);
    mRecentList->setCursor(Qt::PointingHandCursor);
    connect(mRecentList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item)
    {
        if (!item)
        {
            return;
        }
        const QString path = item->data(Qt::UserRole).toString();
        if (!path.isEmpty())
        {
            mWindow->openRecentFile(path);
        }
    });
    recentColumn->addWidget(mRecentList);
    recentColumn->addStretch(1);

    leftColumn->addSpacing(10);
    leftColumn->addWidget(headingLabel(tr("Help"), body));
    auto* manual = createLinkButton(tr("User Manual"), body);
    manual->setObjectName(QStringLiteral("welcomeHelpButton"));
    connect(manual, &QPushButton::clicked, this, []()
    {
        SuHelp::openUserManual();
    });
    leftColumn->addWidget(manual, 0, Qt::AlignLeft);

    auto* projectHome = createLinkButton(tr("Project Home"), body);
    projectHome->setObjectName(QStringLiteral("welcomeHelpButton"));
    connect(projectHome, &QPushButton::clicked, this, []()
    {
        QDesktopServices::openUrl(SuHelp::projectUrl());
    });
    leftColumn->addWidget(projectHome, 0, Qt::AlignLeft);

    auto* reportIssue = createLinkButton(tr("Report an Issue"), body);
    reportIssue->setObjectName(QStringLiteral("welcomeHelpButton"));
    connect(reportIssue, &QPushButton::clicked, this, []()
    {
        QDesktopServices::openUrl(SuHelp::issueTrackerUrl());
    });
    leftColumn->addWidget(reportIssue, 0, Qt::AlignLeft);
    leftColumn->addStretch(1);

    columns->addLayout(leftColumn, 0);
    columns->addLayout(recentColumn, 1);
    bodyLayout->addLayout(columns, 1);

    if (auto* outer = qobject_cast<QVBoxLayout*>(layout()))
    {
        outer->addWidget(mScrollArea);
    }

    updateStartLinks();
    rebuildRecentFiles();
}

void SuWelcomePage::updateStartLinks()
{
    for (QPushButton* button : std::as_const(mStartButtons))
    {
        const QString commandId = button->property("gusuCommandId").toString();
        QAction* action = mWindow->commandAction(commandId);
        if (!action)
        {
            button->setEnabled(false);
            continue;
        }
        QString label = labelWithoutMnemonic(action->text());
        if (commandId == QLatin1String(SuWindowActionIds::NewProjectCommand))
        {
            // The menu command sits under File > New, so its menu label is only "Project...".
            label = tr("New Project...");
        }
        const QString shortcut = action->shortcut().toString(QKeySequence::NativeText);
        button->setText(label);
        button->setToolTip(shortcut.isEmpty() ? label : QStringLiteral("%1 (%2)").arg(label, shortcut));
        button->setEnabled(action->isEnabled());
    }
}

void SuWelcomePage::rebuildRecentFiles()
{
    if (!mRecentList)
    {
        return;
    }
    mRecentList->clear();

    const QStringList files = mWindow->recentFiles();
    for (const QString& path : files)
    {
        const QFileInfo info { path };
        const QString text = QStringLiteral("%1 @ %2").arg(info.fileName(), abbreviatedDirectory(info.absolutePath()));
        auto* item = new QListWidgetItem { SuIcons::icon(SuIconNames::FileText), text, mRecentList };
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }

    if (mRecentList->count() == 0)
    {
        auto* empty = new QListWidgetItem { tr("No recent files"), mRecentList };
        empty->setFlags(Qt::NoItemFlags);
    }

    // The list keeps the height of ten rows and sits directly under its heading; more entries
    // stay reachable through its scroll bar.
    const int rowHeight = mRecentList->sizeHintForRow(0);
    if (rowHeight > 0)
    {
        const int tenRows = rowHeight * RecentFileRowLimit + 2 * mRecentList->frameWidth();
        mRecentList->setFixedHeight(qMax(tenRows, MinimumRecentListHeight));
    }
}

QT_END_NAMESPACE
