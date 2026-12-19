// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDiffViewCreator.h"

#include "PluginInfo.h"
#include "SuDiffFiles.h"
#include "SuDiffModel.h"
#include "SuDiffServiceImpl.h"
#include "SuDiffView.h"
#include "SuDiffViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"

#include <QIcon>

#include <memory>

QT_BEGIN_NAMESPACE

QString SuDiffViewCreator::defaultWindowTitle() const
{
    return tr("Compare");
}

QIcon SuDiffViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::Diff);
}

bool SuDiffViewCreator::singleInstancePerWindow() const
{
    return false;
}

QcwView* SuDiffViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    auto* view = new SuDiffView { parent };
    auto* model = new SuDiffModel { view };

    QString leftPath;
    QString rightPath;
    QString leftLabel;
    QString rightLabel;
    if (args.size() > 0)
    {
        leftPath = args.at(0).toString();
    }
    if (args.size() > 1)
    {
        rightPath = args.at(1).toString();
    }
    if (args.size() > 2)
    {
        leftLabel = args.at(2).toString();
    }
    if (args.size() > 3)
    {
        rightLabel = args.at(3).toString();
    }

    QString leftText;
    QString rightText;
    QString error;
    if (!leftPath.isEmpty())
    {
        readSuDiffFile(leftPath, &leftText, &error);
    }
    if (!rightPath.isEmpty())
    {
        readSuDiffFile(rightPath, &rightText, &error);
    }
    if (leftLabel.isEmpty())
    {
        leftLabel = leftPath;
    }
    if (rightLabel.isEmpty())
    {
        rightLabel = rightPath;
    }

    const auto highlight = [](const QString& path, const QString& text)
    {
        if (auto* provider = syntaxHighlightProviderForPath(path))
        {
            if (provider->supportsPath(path))
            {
                return provider->highlight(path, text);
            }
        }
        return SuTextHighlightSpans {};
    };
    model->setTexts(leftText, rightText, leftLabel, rightLabel);
    view->setModel(model);
    view->setSideLabels(leftLabel, rightLabel);
    view->setSourceHighlights(highlight(leftPath, leftText), highlight(rightPath, rightText));

    if (!leftPath.isEmpty() || !rightPath.isEmpty())
    {
        // The generic view reloads its file sides on Refresh. A service-created view may have
        // been seeded with an open buffer; Refresh deliberately goes back to the files on disk.
        QObject::connect(view, &SuDiffView::refreshRequested, view,
                         [view, highlight, leftPath, rightPath, leftLabel, rightLabel]()
        {
            QString leftReloaded;
            QString rightReloaded;
            QString error;
            if (!leftPath.isEmpty())
            {
                readSuDiffFile(leftPath, &leftReloaded, &error);
            }
            if (!rightPath.isEmpty())
            {
                readSuDiffFile(rightPath, &rightReloaded, &error);
            }
            if (view->model())
            {
                view->model()->setTexts(leftReloaded, rightReloaded, leftLabel, rightLabel);
                view->setSideLabels(leftLabel, rightLabel);
                view->setSourceHighlights(highlight(leftPath, leftReloaded), highlight(rightPath, rightReloaded));
            }
        });
    }
    return view;
}

void SuDiffViewCreator::doRegisterContributions()
{
    SuServices::add<SuDiffService>(std::make_unique<SuDiffServiceImpl>());
}

QCW_PLUGIN_IMPLEMENT(SuDiffViewCreator, SuDiffViewTypes::DiffView)

QT_END_NAMESPACE
