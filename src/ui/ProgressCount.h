#pragma once

#include <QProgressBar>
#include <QProgressDialog>

// La barra muestra cuantos van hechos del total ("1/10") en vez del porcentaje.
inline void showCountInProgress(QProgressDialog &dialog)
{
    auto *bar = new QProgressBar;
    bar->setAlignment(Qt::AlignCenter);
    bar->setFormat(QStringLiteral("%v/%m"));
    // La barra nueva trae su propio rango (0-100): hay que darle el del dialogo.
    const int minimum = dialog.minimum();
    const int maximum = dialog.maximum();
    dialog.setBar(bar); // el dialogo pasa a ser su dueno
    dialog.setRange(minimum, maximum);
}
