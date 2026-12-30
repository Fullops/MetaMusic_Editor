#pragma once

#include <QEventLoop>
#include <QThread>

#include <memory>

// Ejecuta `work` en otro hilo y vuelve cuando termina. Mientras tanto el hilo
// de la interfaz sigue atendiendo eventos (dialogo de progreso, Cancelar).
// Quien llama debe impedir la reentrada (dialogo modal o bandera de ocupado) y
// `work` no puede tocar widgets.
template <typename Work>
void runInBackground(Work work)
{
    QEventLoop loop;
    const std::unique_ptr<QThread> thread(QThread::create(std::move(work)));
    QObject::connect(thread.get(), &QThread::finished, &loop, &QEventLoop::quit);
    thread->start();
    loop.exec();
    thread->wait(); // tambien si el bucle acaba porque se cierra la aplicacion
}
