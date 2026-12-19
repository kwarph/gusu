// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectCreatingDialog.h"
#include "SuProjectCreatingPanel.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"

#include <QcwNavigationContentWidget.h>
#include <QcwPluginManager.h>
#include <QcwTreeProxyModel.h>
#include <QcwFixedRowHeightItemDelegate.h>

#include <QDialogButtonBox>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTreeView>
#include <QSplitter>
#include <QTimer>

#include <algorithm>
#include <functional>

QT_BEGIN_NAMESPACE

class SuProjectCreatingDialogPrivate
{
public:
    SuProjectCreatingDialogPrivate(SuProjectCreatingDialog* interface, SuProjectCreatingDialog::CreatorFilter filter);

    void setupUi();
    void buildTypeTree();
    void selectFirstType();
    void showPanel(const QModelIndex& index);
    void clearPanel();
    void createProject();

public:
    SuProjectCreatingDialog* owner;
    QcwNavigationContentWidget* navigationWidget { nullptr };
    QStackedWidget* stack { nullptr };
    QLabel* placeholder { nullptr };
    QStandardItemModel* model { nullptr };
    QcwTreeProxyModel* proxy { nullptr };
    QPushButton* createButton { nullptr };
    QMap<QString, SuProjectCreator*> creators;
    QMap<QString, SuProjectCreatingPanel*> panels;
    SuProjectCreatingDialog::CreatorFilter filter;
};

// -----------------------------------------------------------------------------

SuProjectCreatingDialog::SuProjectCreatingDialog(QWidget* parent, CreatorFilter filter) :
    QcwNavigationContentDialog { parent }, impl { new SuProjectCreatingDialogPrivate { this, std::move(filter) } }
{
    auto* btnBox = buttonBox();
    btnBox->setStandardButtons(QDialogButtonBox::StandardButton::Ok | QDialogButtonBox::StandardButton::Cancel);

    impl->createButton = btnBox->button(QDialogButtonBox::StandardButton::Ok);
    impl->createButton->setText(tr("C&reate"));
    impl->createButton->setEnabled(false);

    impl->setupUi();

    QObject::connect(btnBox, &QDialogButtonBox::accepted, this, [this]
    {
        impl->createProject();
    });
    QObject::connect(btnBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    impl->selectFirstType();
}

SuProjectCreatingDialog::~SuProjectCreatingDialog()
{
    delete impl;
}

// -----------------------------------------------------------------------------

SuProjectCreatingDialogPrivate::SuProjectCreatingDialogPrivate(SuProjectCreatingDialog* interface,
                                                               SuProjectCreatingDialog::CreatorFilter filter) :
    owner { interface }, filter { std::move(filter) }
{
}

void SuProjectCreatingDialogPrivate::setupUi()
{
    navigationWidget = new QcwNavigationContentWidget { owner };
    stack = new QStackedWidget { navigationWidget };

    placeholder = new QLabel { SuProjectCreatingDialog::tr("Select a project type."), stack };
    placeholder->setAlignment(Qt::AlignCenter);
    placeholder->setWordWrap(true);
    stack->addWidget(placeholder);

    navigationWidget->setContentWidget(stack);
    owner->setContentWidget(navigationWidget);

    model = new QStandardItemModel { owner };
    proxy = new QcwTreeProxyModel { owner };
    proxy->setSourceModel(model);

    navigationWidget->treeView()->setModel(proxy);
    navigationWidget->treeView()->setItemDelegate(new QcwFixedRowHeightItemDelegate { navigationWidget->treeView() });
    navigationWidget->filterEdit()->setPlaceholderText(SuProjectCreatingDialog::tr("Filter project types"));

    QObject::connect(navigationWidget->filterEdit(), &QLineEdit::textChanged, owner, [this](const QString& text)
    {
        proxy->setFilterText(text);
        selectFirstType();
    });

    QObject::connect(navigationWidget->treeView()->selectionModel(), &QItemSelectionModel::currentChanged, owner,
                     [this](const QModelIndex& current, const QModelIndex&)
    {
        showPanel(current);
    });

    buildTypeTree();
    navigationWidget->treeView()->expandAll();

    owner->setWindowTitle(SuProjectCreatingDialog::tr("New Project"));

    owner->resize(800, 640);

    QTimer::singleShot(0, [this]()
    {
        navigationWidget->splitter()->setSizes({ 260, navigationWidget->width() - 260 });
    });
}

void SuProjectCreatingDialogPrivate::buildTypeTree()
{
    QMap<QString, QList<SuProjectCreator*>> byCategory;
    const auto plugins = pluginManager->getPluginsByCategory(SuProjectCreator::Category);
    for (auto* plugin : plugins)
    {
        auto* creator = qobject_cast<SuProjectCreator*>(plugin);
        if (!creator)
        {
            continue;
        }

        if (filter && !filter(creator))
        {
            continue;
        }

        const QString type = creator->type();
        if (type.isEmpty() || creators.contains(type))
        {
            continue;
        }

        creators.insert(type, creator);
        const QString rawCategory = creator->projectCategory().trimmed();
        const QString category = rawCategory.isEmpty() ? SuProjectCreatingDialog::tr("Other") : rawCategory;
        byCategory[category].append(creator);
    }

    for (auto category = byCategory.begin(); category != byCategory.end(); ++category)
    {
        auto* categoryItem = new QStandardItem(category.key());
        categoryItem->setEditable(false);

        auto categoryCreators = category.value();
        std::sort(categoryCreators.begin(), categoryCreators.end(),
                  [](const SuProjectCreator* first, const SuProjectCreator* second)
        {
            return first->typeDisplayText().localeAwareCompare(second->typeDisplayText()) < 0;
        });

        for (auto* creator : categoryCreators)
        {
            const QString displayText =
                creator->typeDisplayText().isEmpty() ? creator->type() : creator->typeDisplayText();
            auto* typeItem = new QStandardItem(displayText);
            typeItem->setEditable(false);
            typeItem->setData(creator->type(), Qt::UserRole);
            categoryItem->appendRow(typeItem);
        }

        model->appendRow(categoryItem);
    }

    if (byCategory.isEmpty())
    {
        auto* emptyItem = new QStandardItem(SuProjectCreatingDialog::tr("No project types are available."));
        emptyItem->setEditable(false);
        emptyItem->setEnabled(false);
        model->appendRow(emptyItem);
    }
}

void SuProjectCreatingDialogPrivate::selectFirstType()
{
    const QModelIndex current = navigationWidget->treeView()->currentIndex();
    if (current.isValid() && !current.data(Qt::UserRole).toString().isEmpty())
    {
        return;
    }

    std::function<QModelIndex(const QModelIndex&)> firstType = [this, &firstType](const QModelIndex& parent)
    {
        for (int row = 0; row < proxy->rowCount(parent); ++row)
        {
            const QModelIndex index = proxy->index(row, 0, parent);
            if (!index.data(Qt::UserRole).toString().isEmpty())
            {
                return index;
            }

            const QModelIndex child = firstType(index);
            if (child.isValid())
            {
                return child;
            }
        }

        return QModelIndex {};
    };

    const QModelIndex index = firstType(QModelIndex {});
    if (index.isValid())
    {
        navigationWidget->treeView()->setCurrentIndex(index);
    }
    else
    {
        clearPanel();
    }
}

void SuProjectCreatingDialogPrivate::showPanel(const QModelIndex& index)
{
    const QString type = index.data(Qt::UserRole).toString();
    if (type.isEmpty())
    {
        // A category row selects its first type; a filtered-out row clears the panel.
        if (index.isValid() && proxy->rowCount(index) > 0)
        {
            const QModelIndex child = proxy->index(0, 0, index);
            if (!child.data(Qt::UserRole).toString().isEmpty())
            {
                navigationWidget->treeView()->setCurrentIndex(child);
                return;
            }
        }

        clearPanel();
        return;
    }

    SuProjectCreator* creator = creators.value(type);
    if (!creator)
    {
        clearPanel();
        return;
    }

    SuProjectCreatingPanel* panel = panels.value(type);
    if (!panel)
    {
        panel = creator->createCreatingPanel();
        if (!panel)
        {
            QMessageBox::warning(owner, SuProjectCreatingDialog::tr("New Project"),
                                 SuProjectCreatingDialog::tr("The project type '%1' has no creation panel.").arg(type));
            clearPanel();
            return;
        }

        panel->setParent(stack);
        stack->addWidget(panel);
        panels.insert(type, panel);

        QObject::connect(panel, &SuProjectCreatingPanel::readyToCreate, owner, [this, panel](bool ready)
        {
            if (stack->currentWidget() == panel)
            {
                createButton->setEnabled(ready);
            }
        });
    }

    stack->setCurrentWidget(panel);

    const QString category = index.parent().data().toString();
    if (category.isEmpty())
    {
        navigationWidget->navigationLabel()->setText(index.data().toString());
    }
    else
    {
        navigationWidget->navigationLabel()->setText(
            QStringLiteral("<b>%1</b>&nbsp;&nbsp;|&nbsp;&nbsp;<b>%2</b>").arg(category, index.data().toString()));
    }

    createButton->setEnabled(panel->canCreate());
}

void SuProjectCreatingDialogPrivate::clearPanel()
{
    stack->setCurrentWidget(placeholder);
    navigationWidget->navigationLabel()->clear();
    createButton->setEnabled(false);
}

void SuProjectCreatingDialogPrivate::createProject()
{
    auto* panel = qobject_cast<SuProjectCreatingPanel*>(stack->currentWidget());
    if (!panel)
    {
        return;
    }

    const auto created = panel->create();
    if (!created.first)
    {
        if (!created.second.isEmpty())
        {
            QMessageBox::warning(owner, SuProjectCreatingDialog::tr("New Project"), created.second);
        }
        return;
    }

    const auto added = projectManager->add(created.first);
    if (!added.first)
    {
        // add() only takes ownership on success; let the panel remove what it created.
        panel->discardProject(created.first);
        QMessageBox::warning(owner, SuProjectCreatingDialog::tr("New Project"), added.second);
        return;
    }

    owner->accept();
}

QT_END_NAMESPACE
