// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsDiffViewCreator.h"

#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuVcsDiffView.h"
#include "SuVcsTypes.h"
#include "SuVcsViewTypes.h"

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuVcsDiffViewCreator::defaultWindowTitle() const
{
    return tr("Diff");
}

QIcon SuVcsDiffViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::Diff);
}

bool SuVcsDiffViewCreator::singleInstancePerWindow() const
{
    // One comparison per file and direction; a window may hold several.
    return false;
}

QcwView* SuVcsDiffViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    auto* view = new SuVcsDiffView { parent };
    // Resolved per call: the language editor plugin may have loaded after this creator.
    view->setHighlightFunction([](const QString& path, const QString& text)
    {
        if (auto* provider = syntaxHighlightProviderForPath(path))
        {
            if (provider->supportsPath(path))
            {
                return provider->highlight(path, text);
            }
        }
        return SuTextHighlightSpans {};
    });

    if (args.size() < 5)
    {
        // Restored without its arguments cannot know what to compare; the view shows its own
        // "no file" message and stays inert.
        return view;
    }

    SuVcsDiffView::Side left;
    SuVcsDiffView::Side right;
    const QString root = args.at(0).toString();
    left.path = args.at(1).toString();
    left.revision = static_cast<SuVcsRevision>(args.at(2).toInt());
    right.path = args.at(3).toString();
    right.revision = static_cast<SuVcsRevision>(args.at(4).toInt());
    // Commit comparisons append their object ids; a session saved before they existed simply
    // restores without them.
    if (args.size() >= 7)
    {
        left.revisionId = args.at(5).toString();
        right.revisionId = args.at(6).toString();
    }
    view->setTarget(root, left, right);
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuVcsDiffViewCreator, SuVcsViewTypes::DiffView)

QT_END_NAMESPACE
