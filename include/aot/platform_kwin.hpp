#pragma once

#include "aot/result.hpp"

#include <QEventLoop>
#include <QObject>
#include <QString>

class KWinResultReceiver final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mozilla.always_on_top.Result")

public:
    explicit KWinResultReceiver(QEventLoop* loop);
    bool received() const;
    aot::ToggleResult result() const;

public slots:
    void completed(
        bool ok,
        bool enabled,
        const QString& title,
        const QString& message
    );

private:
    QEventLoop* m_loop;
    bool m_received{false};
    aot::ToggleResult m_result;
};
