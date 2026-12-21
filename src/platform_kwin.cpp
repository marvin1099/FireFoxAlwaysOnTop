#include "aot/platform_kwin.hpp"

#include "aot/kwin_script.hpp"
#include "aot/platform.hpp"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QEventLoop>
#include <QFile>
#include <QDir>
#include <QDBusReply>
#include <QTemporaryFile>
#include <QTimer>

#include <unistd.h>

namespace {

constexpr auto kKWinService = "org.kde.KWin";
constexpr auto kKWinScriptingPath = "/Scripting";
constexpr auto kKWinScriptingInterface = "org.kde.kwin.Scripting";
constexpr auto kResultPath = "/org/mozilla/always_on_top/Result";

QDBusMessage callKWin(
    const QString& method,
    const QString& scriptPath = {},
    const QString& pluginName = {}
)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kKWinService),
        QString::fromLatin1(kKWinScriptingPath),
        QString::fromLatin1(kKWinScriptingInterface),
        method
    );
    if (!scriptPath.isEmpty()) {
        call << scriptPath << pluginName;
    }
    return QDBusConnection::sessionBus().call(call, QDBus::Block, 3000);
}

} // namespace

KWinResultReceiver::KWinResultReceiver(QEventLoop* loop)
    : m_loop(loop)
{
}

bool KWinResultReceiver::received() const
{
    return m_received;
}

aot::ToggleResult KWinResultReceiver::result() const
{
    return m_result;
}

void KWinResultReceiver::completed(
    bool ok,
    bool enabled,
    const QString& title,
    const QString& message
)
{
    m_received = true;
    if (ok) {
        m_result = aot::success(
            enabled,
            title.toUtf8().toStdString()
        );
    } else {
        m_result = aot::failure(message.toUtf8().toStdString());
    }
    m_loop->quit();
}

aot::ToggleResult toggleKWinWayland()
{
    static int argumentCount = 1;
    static char applicationName[] = "always_on_top";
    static char* arguments[] = {applicationName, nullptr};
    static QCoreApplication application(argumentCount, arguments);

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || bus.interface() == nullptr) {
        return aot::unsupported(
            "The KDE Plasma Wayland backend could not connect to the "
            "session D-Bus."
        );
    }

    const QDBusReply<bool> serviceRegistered =
        bus.interface()->isServiceRegistered(QString::fromLatin1(kKWinService));
    if (!serviceRegistered.isValid() || !serviceRegistered.value()) {
        return aot::unsupported(
            "This Wayland compositor does not expose the KWin scripting "
            "service. Generic Wayland does not provide a cross-application "
            "always-on-top API."
        );
    }

    static unsigned int requestNumber = 0;
    ++requestNumber;
    const QString requestSuffix =
        QStringLiteral("p%1.r%2").arg(getpid()).arg(requestNumber);
    const QString serviceName =
        QStringLiteral("org.mozilla.always_on_top.Host.%1").arg(requestSuffix);
    const QString pluginName =
        QStringLiteral("aot_native_messaging_%1").arg(requestSuffix);
    if (!bus.registerService(serviceName)) {
        return aot::failure(
            "Could not register the temporary KWin result D-Bus service: "
            + bus.lastError().message().toUtf8().toStdString()
        );
    }

    QTemporaryFile scriptFile;
    scriptFile.setFileTemplate(
        QDir::tempPath() + QStringLiteral("/aot-kwin-XXXXXX.js")
    );
    if (!scriptFile.open()) {
        bus.unregisterService(serviceName);
        return aot::failure("Could not create the temporary KWin script.");
    }

    const auto script =
        aot::makeKWinToggleScript(serviceName.toUtf8().toStdString());
    if (scriptFile.write(script.data(), static_cast<qint64>(script.size()))
            != static_cast<qint64>(script.size())
        || !scriptFile.flush()) {
        scriptFile.close();
        bus.unregisterService(serviceName);
        return aot::failure("Could not write the temporary KWin script.");
    }
    scriptFile.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    const QString scriptPath = scriptFile.fileName();
    scriptFile.close();

    QEventLoop eventLoop;
    KWinResultReceiver receiver(&eventLoop);
    if (!bus.registerObject(
            QString::fromLatin1(kResultPath),
            &receiver,
            QDBusConnection::ExportAllSlots)) {
        bus.unregisterService(serviceName);
        return aot::failure(
            "Could not export the temporary KWin result receiver."
        );
    }

    const QDBusMessage loadReply =
        callKWin(QStringLiteral("loadScript"), scriptPath, pluginName);
    if (loadReply.type() == QDBusMessage::ErrorMessage) {
        bus.unregisterObject(QString::fromLatin1(kResultPath));
        bus.unregisterService(serviceName);
        return aot::unsupported(
            "KWin could not load its temporary always-on-top script: "
            + loadReply.errorMessage().toUtf8().toStdString()
        );
    }
    if (loadReply.arguments().isEmpty()
        || loadReply.arguments().first().toInt() < 0) {
        bus.unregisterObject(QString::fromLatin1(kResultPath));
        bus.unregisterService(serviceName);
        return aot::failure(
            "KWin did not load the temporary always-on-top script."
        );
    }

    const QDBusMessage startReply = callKWin(QStringLiteral("start"));
    if (startReply.type() == QDBusMessage::ErrorMessage) {
        QDBusMessage unload = QDBusMessage::createMethodCall(
            QString::fromLatin1(kKWinService),
            QString::fromLatin1(kKWinScriptingPath),
            QString::fromLatin1(kKWinScriptingInterface),
            QStringLiteral("unloadScript")
        );
        unload << pluginName;
        bus.call(unload, QDBus::Block, 1000);
        bus.unregisterObject(QString::fromLatin1(kResultPath));
        bus.unregisterService(serviceName);
        return aot::failure(
            "KWin could not start its temporary always-on-top script: "
            + startReply.errorMessage().toUtf8().toStdString()
        );
    }

    QTimer::singleShot(3000, &eventLoop, &QEventLoop::quit);
    eventLoop.exec();

    QDBusMessage unload = QDBusMessage::createMethodCall(
        QString::fromLatin1(kKWinService),
        QString::fromLatin1(kKWinScriptingPath),
        QString::fromLatin1(kKWinScriptingInterface),
        QStringLiteral("unloadScript")
    );
    unload << pluginName;
    bus.call(unload, QDBus::Block, 1000);
    bus.unregisterObject(QString::fromLatin1(kResultPath));
    bus.unregisterService(serviceName);

    if (!receiver.received()) {
        return aot::failure(
            "KWin did not return a result for the window toggle request."
        );
    }
    return receiver.result();
}
