// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Service table and lifecycle: registration order, get/ensure semantics, failures and stop order.

#include "SuService.h"
#include "SuServices.h"

#include <QCoreApplication>
#include <QTextStream>

#include <utility>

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

class ContractA : public SuService
{
};

class ContractB : public SuService
{
};

class ContractC : public SuService
{
};

class ContractD : public SuService
{
};

class ContractE : public SuService
{
};

class ContractF : public SuService
{
};

class ContractG : public SuService
{
};

class ContractH : public SuService
{
};

class ContractI : public SuService
{
};

template <typename Contract>
class TestService : public Contract
{
public:
    explicit TestService(QString name, QStringList* log, bool failInitialize = false, bool failStart = false) :
        mName { std::move(name) }, mLog { log }, mFailInitialize { failInitialize }, mFailStart { failStart }
    {
    }

    ~TestService() override
    {
        if (mLog)
        {
            mLog->append(mName + QStringLiteral(".destroy"));
        }
    }

    QString serviceName() const override
    {
        return mName;
    }

    bool initialize(QString* error) override
    {
        if (mLog)
        {
            mLog->append(mName + QStringLiteral(".init"));
        }
        if (mFailInitialize)
        {
            if (error)
            {
                *error = mName + QStringLiteral(" cannot initialize");
            }
            return false;
        }
        return true;
    }

    bool start(QString* error) override
    {
        if (mLog)
        {
            mLog->append(mName + QStringLiteral(".start"));
        }
        if (mFailStart)
        {
            if (error)
            {
                *error = mName + QStringLiteral(" cannot start");
            }
            return false;
        }
        return true;
    }

    void stop() override
    {
        if (mLog)
        {
            mLog->append(mName + QStringLiteral(".stop"));
        }
    }

private:
    QString mName;
    QStringList* mLog { nullptr };
    bool mFailInitialize { false };
    bool mFailStart { false };
};

int countEntries(const QStringList& log, const QString& entry)
{
    return log.count(entry);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuServices::resetForTesting();

    QStringList log;
    SuServices::add<ContractA>(std::make_unique<TestService<ContractA>>(QStringLiteral("A"), &log));
    SuServices::add<ContractB>(std::make_unique<TestService<ContractB>>(QStringLiteral("B"), &log));
    SuServices::add<ContractC>(std::make_unique<TestService<ContractC>>(QStringLiteral("C"), &log),
                               SuServicePolicy::Lazy);

    check(SuServices::get<ContractA>() == nullptr, QStringLiteral("get() does not activate an eager service"));
    check(SuServices::state<ContractA>() == SuServiceState::Constructed, QStringLiteral("A starts Constructed"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("startEager succeeds: %1").arg(error));
    check(log == QStringList { QStringLiteral("A.init"), QStringLiteral("A.start"), QStringLiteral("B.init"),
                              QStringLiteral("B.start") },
          QStringLiteral("eager services start in registration order"));

    auto* a = SuServices::get<ContractA>();
    check(a != nullptr, QStringLiteral("get() returns a ready eager service"));
    check(SuServices::state<ContractA>() == SuServiceState::Ready, QStringLiteral("A is Ready"));
    check(SuServices::ensure<ContractB>() == SuServices::get<ContractB>(),
          QStringLiteral("ensure() on a ready service does not restart it"));
    check(countEntries(log, QStringLiteral("B.init")) == 1, QStringLiteral("B initialized once"));

    auto* c = SuServices::ensure<ContractC>();
    check(c != nullptr, QStringLiteral("ensure() activates a lazy service"));
    check(SuServices::state<ContractC>() == SuServiceState::Ready, QStringLiteral("C is Ready"));
    check(log.mid(4) == QStringList { QStringLiteral("C.init"), QStringLiteral("C.start") },
          QStringLiteral("lazy activation runs initialize then start"));
    check(SuServices::get<ContractC>() == c, QStringLiteral("get() returns the activated lazy service"));

    SuServices::add<ContractG>(std::make_unique<TestService<ContractG>>(QStringLiteral("G"), &log));
    check(SuServices::state<ContractG>() == SuServiceState::Constructed,
          QStringLiteral("an eager service registered after startEager stays Constructed"));
    check(SuServices::get<ContractG>() == nullptr,
          QStringLiteral("get() does not return a late eager service"));

    SuServices::add<ContractA>(std::make_unique<TestService<ContractA>>(QStringLiteral("A2"), &log));
    check(SuServices::get<ContractA>() == a, QStringLiteral("duplicate registration keeps the first service"));
    check(countEntries(log, QStringLiteral("A2.destroy")) == 1, QStringLiteral("refused service is deleted"));

    const int beforeShutdown = log.size();
    SuServices::shutdown();
    check(log.mid(beforeShutdown, 3) == QStringList { QStringLiteral("C.stop"), QStringLiteral("B.stop"),
                                                      QStringLiteral("A.stop") },
          QStringLiteral("shutdown stops ready services in reverse order"));
    check(SuServices::get<ContractA>() == nullptr, QStringLiteral("get() is empty after shutdown"));
    check(SuServices::state<ContractA>() == SuServiceState::NotInstalled,
          QStringLiteral("shutdown removes registrations"));

    // Eager failure aborts startEager and leaves the service Failed; stop is never called.
    SuServices::resetForTesting();
    log.clear();
    SuServices::add<ContractD>(std::make_unique<TestService<ContractD>>(
        QStringLiteral("D"), &log, false, true));
    error.clear();
    check(!SuServices::startEager(&error), QStringLiteral("startEager reports an eager failure"));
    check(!error.isEmpty(), QStringLiteral("startEager returns the reason: %1").arg(error));
    check(SuServices::state<ContractD>() == SuServiceState::Failed, QStringLiteral("D is Failed"));
    check(SuServices::get<ContractD>() == nullptr, QStringLiteral("failed service is not returned"));
    check(SuServices::lastError().contains(QStringLiteral("D")), QStringLiteral("lastError names the service"));
    SuServices::shutdown();
    check(countEntries(log, QStringLiteral("D.stop")) == 0, QStringLiteral("failed service is not stopped"));

    // Lazy failure is cached; a second ensure does not retry.
    SuServices::resetForTesting();
    log.clear();
    SuServices::add<ContractE>(std::make_unique<TestService<ContractE>>(
        QStringLiteral("E"), &log, true, false), SuServicePolicy::Lazy);
    check(SuServices::ensure<ContractE>() == nullptr, QStringLiteral("lazy initialize failure returns null"));
    check(SuServices::state<ContractE>() == SuServiceState::Failed, QStringLiteral("E is Failed"));
    check(SuServices::ensure<ContractE>() == nullptr, QStringLiteral("second ensure returns null"));
    check(countEntries(log, QStringLiteral("E.init")) == 1, QStringLiteral("failed lazy activation is not retried"));
    SuServices::shutdown();

    // get() never activates a lazy service.
    SuServices::resetForTesting();
    log.clear();
    SuServices::add<ContractF>(std::make_unique<TestService<ContractF>>(QStringLiteral("F"), &log),
                               SuServicePolicy::Lazy);
    check(SuServices::get<ContractF>() == nullptr, QStringLiteral("get() does not activate lazy services"));
    check(SuServices::state<ContractF>() == SuServiceState::Constructed,
          QStringLiteral("lazy service stays Constructed"));
    check(log.isEmpty(), QStringLiteral("no lifecycle call happened"));
    // Keyed instances: the same contract can hold one singleton and any number of named slots.
    // Language services use this to keep clangd and rust-analyzer alive side by side.
    SuServices::resetForTesting();
    log.clear();
    SuServices::add<ContractH>(QStringLiteral("alpha"),
                               std::make_unique<TestService<ContractH>>(QStringLiteral("H-alpha"), &log));
    SuServices::add<ContractH>(QStringLiteral("beta"),
                               std::make_unique<TestService<ContractH>>(QStringLiteral("H-beta"), &log));
    SuServices::add<ContractI>(std::make_unique<TestService<ContractI>>(QStringLiteral("I"), &log));

    check(SuServices::get<ContractH>() == nullptr, QStringLiteral("unkeyed lookup ignores keyed registrations"));
    check(SuServices::get<ContractH>(QStringLiteral("alpha")) == nullptr,
          QStringLiteral("keyed get() does not activate an eager service"));
    check(SuServices::state<ContractH>(QStringLiteral("alpha")) == SuServiceState::Constructed,
          QStringLiteral("keyed state() reports the matching slot"));
    check(SuServices::state<ContractH>() == SuServiceState::NotInstalled,
          QStringLiteral("unkeyed state() reports the singleton slot only"));

    error.clear();
    check(SuServices::startEager(&error), QStringLiteral("startEager starts keyed and singleton entries: %1").arg(error));
    check(log == QStringList { QStringLiteral("H-alpha.init"), QStringLiteral("H-alpha.start"),
                              QStringLiteral("H-beta.init"), QStringLiteral("H-beta.start"),
                              QStringLiteral("I.init"), QStringLiteral("I.start") },
          QStringLiteral("keyed entries start in registration order with the singleton"));

    auto* alpha = SuServices::get<ContractH>(QStringLiteral("alpha"));
    auto* beta = SuServices::get<ContractH>(QStringLiteral("beta"));
    check(alpha != nullptr && beta != nullptr, QStringLiteral("both keyed services are reachable"));
    check(alpha != beta, QStringLiteral("keyed slots hold distinct instances"));
    check(SuServices::get<ContractH>(QStringLiteral("gamma")) == nullptr,
          QStringLiteral("an unknown key answers null instead of falling back"));
    check(SuServices::get<ContractI>() != nullptr, QStringLiteral("the singleton slot still resolves"));

    SuServices::add<ContractH>(QStringLiteral("alpha"),
                               std::make_unique<TestService<ContractH>>(QStringLiteral("H-alpha2"), &log));
    check(SuServices::get<ContractH>(QStringLiteral("alpha")) == alpha,
          QStringLiteral("a duplicate key keeps the first service"));
    check(countEntries(log, QStringLiteral("H-alpha2.destroy")) == 1,
          QStringLiteral("the refused duplicate is deleted"));

    const int beforeKeyedShutdown = log.size();
    SuServices::shutdown();
    check(log.mid(beforeKeyedShutdown, 2) == QStringList { QStringLiteral("I.stop"),
                                                            QStringLiteral("H-beta.stop") },
          QStringLiteral("shutdown stops keyed and singleton entries in reverse order"));
    check(SuServices::get<ContractH>(QStringLiteral("alpha")) == nullptr,
          QStringLiteral("keyed registrations are removed by shutdown"));

    SuServices::resetForTesting();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
