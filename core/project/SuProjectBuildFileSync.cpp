// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectBuildFileSync.h"

#include "SuServices.h"

#include <QFileInfo>
#include <QHash>
#include <QObject>

#include <vector>

namespace
{

class Router;

Router* gRouter = nullptr;

class Router final : public SuProjectBuildFileSync
{
public:
    ~Router() override
    {
        if (gRouter == this)
        {
            gRouter = nullptr;
        }
    }

    void addBackend(std::unique_ptr<SuProjectBuildFileSync> backend)
    {
        if (backend)
        {
            mBackends.push_back(std::move(backend));
        }
    }

    bool isAvailableFor(const QString& path) const override
    {
        return backendFor(path) != nullptr;
    }

    bool isManaging(const QString& path) const override
    {
        auto* backend = backendFor(path);
        return backend && backend->isManaging(path);
    }

    bool setManaging(const QString& path, bool enabled) override
    {
        auto* backend = backendFor(path);
        return backend && backend->setManaging(path, enabled);
    }

    QString actionText(const QString& path = {}) const override
    {
        auto* backend = backendFor(path);
        if (!backend && !mBackends.empty())
        {
            backend = mBackends.front().get();
        }
        return backend ? backend->actionText(path) : QString();
    }

    QString fileDialogFilter(const QString& path = {}) const override
    {
        auto* backend = backendFor(path);
        if (!backend && !mBackends.empty())
        {
            backend = mBackends.front().get();
        }
        return backend ? backend->fileDialogFilter(path) : QString();
    }

    SuProjectBuildFileSyncResult addExistingFiles(const QStringList& files) override
    {
        SuProjectBuildFileSyncResult result;
        QHash<SuProjectBuildFileSync*, QStringList> groups;
        for (const QString& file : files)
        {
            if (auto* backend = backendFor(file))
            {
                groups[backend].append(file);
            }
            else
            {
                result.skipped.append(file);
                result.messages.append(
                    QObject::tr("%1 is not covered by a build file gusu can manage.").arg(QFileInfo { file }.fileName()));
            }
        }
        for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        {
            const SuProjectBuildFileSyncResult part = it.key()->addExistingFiles(it.value());
            result.added.append(part.added);
            result.skipped.append(part.skipped);
            result.messages.append(part.messages);
        }
        return result;
    }

    void pathsCreated(const QStringList& paths) override
    {
        for (const auto& backend : mBackends)
        {
            backend->pathsCreated(paths);
        }
    }

    void pathsMoved(const QString& oldPath, const QString& newPath) override
    {
        for (const auto& backend : mBackends)
        {
            backend->pathsMoved(oldPath, newPath);
        }
    }

    void pathsRemoved(const QStringList& paths) override
    {
        for (const auto& backend : mBackends)
        {
            backend->pathsRemoved(paths);
        }
    }

private:
    SuProjectBuildFileSync* backendFor(const QString& path) const
    {
        for (const auto& backend : mBackends)
        {
            if (path.isEmpty() || backend->isAvailableFor(path))
            {
                return backend.get();
            }
        }
        return nullptr;
    }

    std::vector<std::unique_ptr<SuProjectBuildFileSync>> mBackends;
};

} // namespace

QT_BEGIN_NAMESPACE

QString SuProjectBuildFileSync::serviceName() const
{
    return QStringLiteral("project build file sync");
}

void suRegisterProjectBuildFileSync(std::unique_ptr<SuProjectBuildFileSync> backend)
{
    if (!backend)
    {
        return;
    }
    if (!gRouter)
    {
        auto router = std::make_unique<Router>();
        gRouter = router.get();
        SuServices::add<SuProjectBuildFileSync>(std::move(router));
    }
    gRouter->addBackend(std::move(backend));
}

QT_END_NAMESPACE
