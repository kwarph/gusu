// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuBuildGate: the "build the owning project, then launch" sequencing used by Run and Debug.

#include "SuBuildGate.h"
#include "SuBuildService.h"
#include "SuBuildTypes.h"

#include <QCoreApplication>
#include <QSettings>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

class FakeBuildService : public SuBuildService
{
public:
    using SuBuildService::SuBuildService;

    bool build(const SuBuildRequest& request, QString* error) override
    {
        ++buildCount;
        lastRequest = request;
        if (failStart)
        {
            if (error)
            {
                *error = startError;
            }
            return false;
        }
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void cancel(const QString&) override
    {
    }

    SuBuildState stateForProject(const QString&) const override
    {
        return state;
    }

    SuBuildRequest requestForProject(const QString& projectName, SuBuildAction action, QString* error) const override
    {
        return requestForProject(projectName, activeConfiguration, action, error);
    }

    SuBuildRequest requestForProject(const QString& projectName,
                                     const QString& configurationId,
                                     SuBuildAction action,
                                     QString* error) const override
    {
        if (error)
        {
            error->clear();
        }
        SuBuildRequest request;
        request.projectName = projectName;
        request.projectDirectory = QStringLiteral("/tmp/") + projectName;
        request.action = action;
        request.configuration.id = configurationId.isEmpty() ? activeConfiguration : configurationId;
        return request;
    }

    QList<SuBuildConfiguration> configurationsForProject(const QString&, QString*) const override
    {
        return {};
    }

    QList<SuBuildArtifact> artifactsForProject(const QString&) const override
    {
        return {};
    }

    void refreshArtifacts(const QString&) override
    {
    }

    void finish(const SuBuildResult& result)
    {
        emit finished(result);
    }

    int buildCount { 0 };
    SuBuildRequest lastRequest;
    SuBuildState state { SuBuildState::Idle };
    bool failStart { false };
    QString startError;
    QString activeConfiguration { QStringLiteral("debug") };
};
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/build"));
        settings.sync();
    }

    FakeBuildService service;
    SuBuildGate gate;
    gate.setBuildService(&service);

    // A build for the requested project/configuration starts and completes exactly once, and
    // only the matching result is accepted.
    bool called = false;
    bool success = false;
    QString message;
    check(gate.buildBeforeLaunch(QStringLiteral("project"), QStringLiteral("release"),
                                 [&](bool value, const QString& text)
    {
        called = true;
        success = value;
        message = text;
    }),
          QStringLiteral("the gate starts a build"));
    check(service.buildCount == 1 && service.lastRequest.projectName == QStringLiteral("project") &&
              service.lastRequest.configuration.id == QStringLiteral("release"),
          QStringLiteral("the build request carries the project and configuration"));
    const QString buildId = service.lastRequest.buildId;

    SuBuildResult result;
    result.buildId = buildId;
    result.projectName = QStringLiteral("other");
    result.success = true;
    service.finish(result);
    check(!called, QStringLiteral("a result for another project is ignored"));

    result.projectName = QStringLiteral("project");
    result.buildId = QStringLiteral("stale");
    service.finish(result);
    check(!called, QStringLiteral("a result for another build id is ignored"));

    result.buildId = buildId;
    result.success = true;
    result.message = QStringLiteral("Build finished.");
    service.finish(result);
    check(called && success && message == QStringLiteral("Build finished."),
          QStringLiteral("the matching successful result completes the launch"));

    // A failed build completes with failure and its message; nothing is launched.
    called = false;
    success = true;
    check(gate.buildBeforeLaunch(QStringLiteral("project"), {},
                                 [&](bool value, const QString& text)
    {
        called = true;
        success = value;
        message = text;
    }),
          QStringLiteral("a second launch starts another build"));
    check(service.lastRequest.configuration.id == QStringLiteral("debug"),
          QStringLiteral("an empty configuration means the active one"));
    const QString secondBuildId = service.lastRequest.buildId;
    result = {};
    result.buildId = secondBuildId;
    result.projectName = QStringLiteral("project");
    result.success = false;
    result.message = QStringLiteral("compile failed");
    service.finish(result);
    check(called && !success && message == QStringLiteral("compile failed"),
          QStringLiteral("a failed build reports the failure"));

    // A build that is already running for the project is joined, not restarted.
    service.state = SuBuildState::Building;
    called = false;
    success = false;
    const int buildsBeforeJoin = service.buildCount;
    check(gate.buildBeforeLaunch(QStringLiteral("project"), {},
                                 [&](bool value, const QString&)
    {
        called = true;
        success = value;
    }),
          QStringLiteral("the gate joins a running build"));
    check(service.buildCount == buildsBeforeJoin, QStringLiteral("joining does not start a duplicate build"));
    result = {};
    result.buildId = QStringLiteral("already-running");
    result.projectName = QStringLiteral("project");
    result.success = true;
    service.finish(result);
    check(called && success, QStringLiteral("the running build's result completes the launch"));
    service.state = SuBuildState::Idle;

    // A build that cannot start completes immediately with the error.
    service.failStart = true;
    service.startError = QStringLiteral("no adapter");
    called = false;
    success = true;
    check(!gate.buildBeforeLaunch(QStringLiteral("project"), {},
                                  [&](bool value, const QString& text)
    {
        called = true;
        success = value;
        message = text;
    }),
          QStringLiteral("a rejected build reports failure"));
    check(called && !success && message == QStringLiteral("no adapter"),
          QStringLiteral("the start error reaches the launch caller"));
    service.failStart = false;

    // Dropping a pending launch (the user asked for another one) must not fire its callback.
    called = false;
    gate.buildBeforeLaunch(QStringLiteral("project"), {}, [&](bool, const QString&)
    {
        called = true;
    });
    gate.cancel();
    result = {};
    result.buildId = service.lastRequest.buildId;
    result.projectName = QStringLiteral("project");
    result.success = true;
    service.finish(result);
    check(!called, QStringLiteral("a canceled gate does not call its completion"));

    // Replacing a pending launch keeps only the newest completion.
    int firstCalls = 0;
    int secondCalls = 0;
    gate.buildBeforeLaunch(QStringLiteral("project"), {}, [&](bool, const QString&)
    {
        ++firstCalls;
    });
    gate.buildBeforeLaunch(QStringLiteral("project"), {}, [&](bool, const QString&)
    {
        ++secondCalls;
    });
    result = {};
    result.buildId = service.lastRequest.buildId;
    result.projectName = QStringLiteral("project");
    result.success = true;
    service.finish(result);
    check(firstCalls == 0 && secondCalls == 1, QStringLiteral("a replacement launch drops the previous completion"));

    // buildBeforeRun=false is the Preferences switch that starts Run/Debug without a build.
    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/build/buildBeforeRun"), false);
        settings.sync();
    }

    FakeBuildService skippedService;
    SuBuildGate skippedGate;
    skippedGate.setBuildService(&skippedService);
    bool skippedCalled = false;
    bool skippedSuccess = false;
    check(skippedGate.buildBeforeLaunch(QStringLiteral("project"), QStringLiteral("release"),
                                        [&](bool value, const QString&)
    {
        skippedCalled = true;
        skippedSuccess = value;
    }),
          QStringLiteral("the gate accepts a launch when building first is disabled"));
    check(skippedCalled && skippedSuccess && skippedService.buildCount == 0,
          QStringLiteral("build-before-run off starts without starting a build"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/build"));
        settings.sync();
    }

    return failures == 0 ? 0 : 1;
}
