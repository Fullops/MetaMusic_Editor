#pragma once

#include <QEventLoop>
#include <QTimer>

#include <functional>

// Espera entre consultas a un servicio web. Con cancelCheck se atiende tambien
// la entrada del usuario (solo con un dialogo modal abierto).
// Devuelve false si el usuario cancelo.
inline bool pauseUnlessCanceled(qint64 ms, const std::function<bool()> &cancelCheck)
{
    if (ms > 0) {
        QEventLoop loop;
        QTimer::singleShot(static_cast<int>(ms), &loop, &QEventLoop::quit);
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&cancelCheck, &loop]() {
            if (cancelCheck && cancelCheck())
                loop.quit();
        });
        poll.start(50);
        loop.exec(cancelCheck ? QEventLoop::AllEvents : QEventLoop::ExcludeUserInputEvents);
    }
    return !(cancelCheck && cancelCheck());
}
