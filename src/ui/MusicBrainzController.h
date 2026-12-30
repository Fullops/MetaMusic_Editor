#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>

#include "musicbrainz/MusicBrainzClient.h"
#include "musicbrainz/MusicBrainzService.h"

class QWidget;

// Lado de red de MusicBrainz para la ventana principal: cliente, busquedas en
// segundo plano con su dialogo de progreso y cache de portadas. No toca la
// lista de pistas.
class MusicBrainzController {
public:
    MusicBrainzController() : m_service(&m_client) {}

    void setContact(const QString &contact) { m_client.setUserAgent(contact); }
    MusicBrainzClient *client() { return &m_client; }
    MusicBrainzService *service() { return &m_service; }

    // Busqueda automatica de todos los grupos. Devuelve false si se cancela.
    bool searchGroups(const QList<MbGroup> &groups, QWidget *parent, QList<MbGroupResult> *results);

    // Portada frontal de una edicion (con cache). Devuelve false si no hay.
    bool cover(const QString &releaseId, QWidget *parent, QByteArray *data, QString *mime,
               QString *error);

private:
    MusicBrainzClient m_client;
    MusicBrainzService m_service;
    QHash<QString, QPair<QByteArray, QString>> m_coverCache; // releaseId -> (datos, mime)
    QSet<QString> m_coverFailed;
};
