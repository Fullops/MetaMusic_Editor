#include "musicbrainz/MusicBrainzService.h"

#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QVector>

#include <algorithm>
#include <numeric>

namespace {

constexpr double kReleaseThreshold = 0.80;
constexpr double kRecordingThreshold = 0.80;
constexpr double kCandidateMinScore = 0.30;
constexpr double kUniqueMargin = 0.05;

QString groupKey(const QString &s)
{
    return s.normalized(QString::NormalizationForm_KC).trimmed().toLower().simplified();
}

// Normaliza para comparar: descompone (NFKD, quita tildes y variantes de
// ancho completo), pasa a minusculas y deja solo letras y numeros.
QString compactForSim(const QString &s)
{
    const QString n = s.normalized(QString::NormalizationForm_KD).toLower();
    QString out;
    out.reserve(n.size());
    for (const QChar ch : n) {
        if (ch.isLetterOrNumber())
            out += ch;
    }
    return out;
}

// Orden local por disco y pista; las pistas sin numero van al final.
QList<int> localOrder(const MbGroup &group)
{
    QList<int> order;
    const int n = static_cast<int>(group.local.size());
    order.reserve(n);
    for (int i = 0; i < n; ++i)
        order << i;
    std::stable_sort(order.begin(), order.end(), [&group](int a, int b) {
        const TrackFields &x = group.local.at(a);
        const TrackFields &y = group.local.at(b);
        const int dx = x.disc > 0 ? x.disc : 1;
        const int dy = y.disc > 0 ? y.disc : 1;
        if (dx != dy)
            return dx < dy;
        const bool hx = x.track > 0;
        const bool hy = y.track > 0;
        if (hx != hy)
            return hx;
        if (hx && x.track != y.track)
            return x.track < y.track;
        return a < b;
    });
    return order;
}

int chooseReleaseForRecording(const MbRecording &rec, const QString &albumHint)
{
    if (rec.releases.isEmpty())
        return -1;
    int best = 0;
    double bestSim = -1.0;
    for (int i = 0; i < rec.releases.size(); ++i) {
        const double s = MusicBrainzService::similarity(rec.releases.at(i).title, albumHint);
        if (s > bestSim) {
            bestSim = s;
            best = i;
        }
    }
    return best;
}

} // namespace

// ---------------------------------------------------------------------------
// MbGroup / MbMappingResult
// ---------------------------------------------------------------------------

QString MbGroup::label() const
{
    const QString a = album.trimmed().isEmpty() ? QStringLiteral("(álbum sin título)") : album.trimmed();
    if (isAlbum) {
        return artist.trimmed().isEmpty()
                   ? QStringLiteral("%1 (%2 pistas)").arg(a).arg(rows.size())
                   : QStringLiteral("%1 — %2 (%3 pistas)").arg(a, artist.trimmed()).arg(rows.size());
    }
    const QString t = title.trimmed().isEmpty() ? QStringLiteral("(pista sin título)") : title.trimmed();
    return artist.trimmed().isEmpty() ? t : QStringLiteral("%1 — %2").arg(t, artist.trimmed());
}

bool MbMappingResult::anyMapped() const
{
    for (int i : mappedIndex) {
        if (i >= 0)
            return true;
    }
    return false;
}

int MbMappingResult::mappedCount() const
{
    int n = 0;
    for (int i : mappedIndex) {
        if (i >= 0)
            ++n;
    }
    return n;
}

// ---------------------------------------------------------------------------
// MusicBrainzService
// ---------------------------------------------------------------------------

MusicBrainzService::MusicBrainzService(MusicBrainzClient *client)
    : m_client(client)
{
}

double MusicBrainzService::similarity(const QString &a, const QString &b)
{
    const QString x = compactForSim(a);
    const QString y = compactForSim(b);
    if (x.isEmpty() || y.isEmpty())
        return 0.0;
    if (x == y)
        return 1.0;
    const QList<uint> ux = x.toUcs4();
    const QList<uint> uy = y.toUcs4();
    const int nx = static_cast<int>(ux.size());
    const int ny = static_cast<int>(uy.size());
    QVector<int> prev(ny + 1), cur(ny + 1);
    for (int j = 0; j <= ny; ++j)
        prev[j] = j;
    for (int i = 1; i <= nx; ++i) {
        cur[0] = i;
        for (int j = 1; j <= ny; ++j) {
            const int cost = (ux.at(i - 1) == uy.at(j - 1)) ? 0 : 1;
            cur[j] = qMin(qMin(prev[j] + 1, cur[j - 1] + 1), prev[j - 1] + cost);
        }
        prev = cur;
    }
    const int maxLen = qMax(nx, ny);
    return qBound(0.0, 1.0 - static_cast<double>(prev[ny]) / maxLen, 1.0);
}

QList<MbGroup> MusicBrainzService::groupRows(const QList<Track> &tracks, const QList<int> &rows)
{
    QList<MbGroup> groups;
    QHash<QString, int> indexByKey;
    for (int row : rows) {
        if (row < 0 || row >= tracks.size())
            continue;
        const Track &t = tracks.at(row);
        const TrackFields &f = t.current;
        const QString artist = f.albumArtist.trimmed().isEmpty() ? f.artist : f.albumArtist;
        const QString albumKey = groupKey(f.album);
        QString key;
        if (!albumKey.isEmpty()) {
            key = QFileInfo(t.filePath).absolutePath() + QChar(0x1f) + albumKey + QChar(0x1f) + groupKey(artist);
        }
        int gi = -1;
        if (!key.isEmpty()) {
            const auto it = indexByKey.constFind(key);
            if (it != indexByKey.constEnd())
                gi = it.value();
        }
        if (gi < 0) {
            groups.append(MbGroup());
            gi = static_cast<int>(groups.size()) - 1;
            if (!key.isEmpty())
                indexByKey.insert(key, gi);
        }
        MbGroup &g = groups[gi];
        if (g.rows.isEmpty()) {
            g.album = f.album;
            g.albumArtist = f.albumArtist;
            g.artist = artist;
            g.title = f.title;
        }
        g.rows << row;
        g.local << f;
        g.durationsMs << t.durationMs;
    }
    for (MbGroup &g : groups)
        g.isAlbum = g.rows.size() >= 2 && !g.album.trimmed().isEmpty();
    return groups;
}

double MusicBrainzService::scoreRelease(const MbRelease &release, const MbGroup &group, QString *explain)
{
    const QList<MbTrack> flat = release.flatTracks();
    const int n = static_cast<int>(group.local.size());
    if (flat.isEmpty() || n == 0)
        return 0.0;

    const double albumSim = similarity(release.title, group.album);
    const QString localArtist = !group.albumArtist.trimmed().isEmpty() ? group.albumArtist : group.artist;
    double artistSim = similarity(release.artistCredit, localArtist);
    if (artistSim < 0.999) {
        for (const TrackFields &l : group.local)
            artistSim = qMax(artistSim, similarity(release.artistCredit, l.artist));
    }

    const bool countMatch = flat.size() == n;
    double titleSim = 0.0;
    double durSim = 0.0;
    if (countMatch) {
        const QList<int> order = localOrder(group);
        int durPairs = 0;
        for (int i = 0; i < n; ++i) {
            const int localIdx = order.at(i);
            titleSim += similarity(flat.at(i).title, group.local.at(localIdx).title);
            const int ld = group.durationsMs.value(localIdx, 0);
            const int md = flat.at(i).lengthMs;
            if (ld > 0 && md > 0) {
                durSim += 1.0 - qMin(1.0, qAbs(ld - md) / 10000.0);
                ++durPairs;
            }
        }
        titleSim /= n;
        durSim = durPairs > 0 ? durSim / durPairs : 0.5;
    }

    const double base = 0.32 * albumSim + 0.25 * artistSim
                      + 0.23 * (countMatch ? 1.0 : 0.0)
                      + 0.13 * titleSim + 0.07 * durSim;
    const double score = countMatch ? base : base * 0.55;
    if (explain) {
        *explain = QStringLiteral("Álbum %1% · Artista %2% · Pistas %3/%4 · Títulos %5% · Duración %6%")
                       .arg(qRound(albumSim * 100)).arg(qRound(artistSim * 100))
                       .arg(flat.size()).arg(n)
                       .arg(qRound(titleSim * 100)).arg(qRound(durSim * 100));
    }
    return qBound(0.0, score, 1.0);
}

double MusicBrainzService::scoreRecording(const MbRecording &rec, const MbGroup &group)
{
    const double titleSim = similarity(rec.title, group.title);
    QString localArtist = !group.artist.trimmed().isEmpty() ? group.artist : group.albumArtist;
    if (localArtist.trimmed().isEmpty() && !group.local.isEmpty())
        localArtist = group.local.first().artist;
    double artistSim = similarity(rec.artistCredit, localArtist);
    if (!group.local.isEmpty())
        artistSim = qMax(artistSim, similarity(rec.artistCredit, group.local.first().artist));
    double albumSim = 0.0;
    if (!group.album.trimmed().isEmpty()) {
        for (const MbRecordingRelease &r : rec.releases)
            albumSim = qMax(albumSim, similarity(r.title, group.album));
    }
    const double mb = qBound(0, rec.mbScore, 100) / 100.0;
    return qBound(0.0, 0.45 * titleSim + 0.35 * artistSim + 0.12 * albumSim + 0.08 * mb, 1.0);
}

MbGroupResult MusicBrainzService::searchGroup(const MbGroup &group,
                                              const std::function<bool()> &cancelled,
                                              const std::function<void(const QString &)> &status)
{
    MbGroupResult res;
    res.group = group;
    const auto isCancelled = [&cancelled]() { return cancelled && cancelled(); };
    const auto setStatus = [&status](const QString &s) {
        if (status)
            status(s);
    };
    const auto finishConfidence = [&res](double threshold) {
        std::stable_sort(res.candidates.begin(), res.candidates.end(),
                         [](const MbCandidate &a, const MbCandidate &b) { return a.score > b.score; });
        if (res.candidates.isEmpty()) {
            res.autoConfident = false;
            return;
        }
        const double top = res.candidates.first().score;
        const bool unique = res.candidates.size() == 1
                            || res.candidates.at(1).score < top - kUniqueMargin
                            || res.candidates.at(1).score < threshold;
        res.autoConfident = top >= threshold && unique;
    };

    QString err;

    // -----------------------------------------------------------------
    // Grupo de una sola pista: buscar grabacion
    // -----------------------------------------------------------------
    if (!group.isAlbum) {
        if (group.local.isEmpty() || group.title.trimmed().isEmpty()) {
            res.error = QStringLiteral("La pista no tiene título para buscar.");
            return res;
        }
        const TrackFields &l = group.local.first();

        // 1) Si el archivo ya trae MBIDs, lookup directo de su edicion.
        if (!l.mbReleaseId.isEmpty() && !l.mbRecordingId.isEmpty()) {
            setStatus(QStringLiteral("Consultando la edición guardada en la etiqueta…"));
            MbRelease rel;
            if (m_client->lookupRelease(l.mbReleaseId, &rel, &err, cancelled)) {
                const QList<MbTrack> flat = rel.flatTracks();
                int idx = -1;
                for (int i = 0; i < flat.size(); ++i) {
                    if (flat.at(i).recordingId == l.mbRecordingId) {
                        idx = i;
                        break;
                    }
                }
                if (idx >= 0) {
                    MbCandidate c;
                    c.source = MbCandidate::Source::ReleaseSearch;
                    c.release = rel;
                    c.recordingTrackIndex = idx;
                    c.matchedRecordingId = l.mbRecordingId;
                    c.recordingTitle = flat.at(idx).title.isEmpty() ? l.title : flat.at(idx).title;
                    c.recordingArtist = flat.at(idx).artist.isEmpty() ? rel.artistCredit : flat.at(idx).artist;
                    c.score = 1.0;
                    c.detailsLoaded = true;
                    res.candidates << c;
                    res.autoConfident = true;
                    return res;
                }
            }
            if (isCancelled()) {
                res.error = QStringLiteral("Cancelado.");
                return res;
            }
            err.clear(); // si el MBID guardado no sirve, se intenta la busqueda normal
        }

        // 2) Busqueda de grabaciones por titulo (+ artista).
        setStatus(QStringLiteral("Buscando «%1» en MusicBrainz…").arg(group.title.left(48)));
        const QString artist = !group.artist.trimmed().isEmpty() ? group.artist : l.artist;
        const QString qTitleOnly = QStringLiteral("recording:\"%1\"").arg(MusicBrainzClient::escapeLucene(group.title));
        QString q = qTitleOnly;
        if (!artist.trimmed().isEmpty())
            q += QStringLiteral(" AND artist:\"%1\"").arg(MusicBrainzClient::escapeLucene(artist));

        QList<MbRecording> recs;
        bool ok = m_client->searchRecordings(q, 6, &recs, &err, cancelled);
        if (isCancelled()) {
            res.error = QStringLiteral("Cancelado.");
            return res;
        }
        if ((!ok || recs.isEmpty()) && !artist.trimmed().isEmpty()) {
            ok = m_client->searchRecordings(qTitleOnly, 6, &recs, &err, cancelled);
            if (isCancelled()) {
                res.error = QStringLiteral("Cancelado.");
                return res;
            }
        }
        if (!ok) {
            res.error = err;
            return res;
        }

        QList<QPair<double, int>> ranked;
        ranked.reserve(recs.size());
        for (int i = 0; i < recs.size(); ++i)
            ranked.append({ scoreRecording(recs.at(i), group), i });
        std::stable_sort(ranked.begin(), ranked.end(),
                         [](const QPair<double, int> &a, const QPair<double, int> &b) { return a.first > b.first; });

        int fetched = 0;
        QString lastErr;
        for (const auto &p : ranked) {
            if (isCancelled()) {
                res.error = QStringLiteral("Cancelado.");
                return res;
            }
            if (p.first < kCandidateMinScore)
                continue;
            if (fetched >= 4)
                break;
            const MbRecording &rec = recs.at(p.second);
            if (rec.releases.isEmpty())
                continue;
            const int ri = chooseReleaseForRecording(rec, group.album);
            const MbRecordingRelease &rr = rec.releases.at(ri);
            ++fetched;
            setStatus(QStringLiteral("Cargando la edición de «%1»…").arg(rec.title.left(40)));
            MbRelease rel;
            QString lerr;
            if (!m_client->lookupRelease(rr.id, &rel, &lerr, cancelled)) {
                lastErr = lerr;
                if (isCancelled()) {
                    res.error = QStringLiteral("Cancelado.");
                    return res;
                }
                continue;
            }
            const QList<MbTrack> flat = rel.flatTracks();
            int idx = -1;
            for (int i = 0; i < flat.size(); ++i) {
                if (flat.at(i).recordingId == rec.id) {
                    idx = i;
                    break;
                }
            }
            if (idx < 0) {
                double best = 0.0;
                for (int i = 0; i < flat.size(); ++i) {
                    const double s = similarity(flat.at(i).title, rec.title);
                    if (s > best && s >= 0.85) {
                        best = s;
                        idx = i;
                    }
                }
            }
            if (idx < 0)
                continue;
            MbCandidate c;
            c.source = MbCandidate::Source::RecordingSearch;
            c.release = rel;
            c.recordingTrackIndex = idx;
            c.matchedRecordingId = rec.id;
            c.recordingTitle = rec.title;
            c.recordingArtist = rec.artistCredit;
            c.score = p.first;
            c.detailsLoaded = true;
            res.candidates << c;
        }
        finishConfidence(kRecordingThreshold);
        if (res.candidates.isEmpty()) {
            if (!lastErr.isEmpty())
                res.error = lastErr;
            else if (res.error.isEmpty())
                res.note = QStringLiteral("Sin coincidencias en MusicBrainz.");
        }
        return res;
    }

    // -----------------------------------------------------------------
    // Grupo de album (2+ pistas): buscar edicion
    // -----------------------------------------------------------------
    QString existingId;
    bool sameIds = true;
    for (const TrackFields &l : group.local) {
        if (l.mbReleaseId.isEmpty())
            continue;
        if (existingId.isEmpty())
            existingId = l.mbReleaseId;
        else if (l.mbReleaseId != existingId)
            sameIds = false;
    }
    if (!existingId.isEmpty() && sameIds) {
        setStatus(QStringLiteral("Consultando la edición guardada en las etiquetas…"));
        MbRelease rel;
        if (m_client->lookupRelease(existingId, &rel, &err, cancelled)) {
            MbCandidate c;
            c.source = MbCandidate::Source::ReleaseSearch;
            c.release = rel;
            c.score = scoreRelease(rel, group);
            c.detailsLoaded = true;
            res.candidates << c;
            res.autoConfident = true;
            return res;
        }
        if (isCancelled()) {
            res.error = QStringLiteral("Cancelado.");
            return res;
        }
    }

    const QString artist = !group.albumArtist.trimmed().isEmpty() ? group.albumArtist : group.artist;
    QString q = QStringLiteral("release:\"%1\"").arg(MusicBrainzClient::escapeLucene(group.album));
    if (!artist.trimmed().isEmpty())
        q += QStringLiteral(" AND artist:\"%1\"").arg(MusicBrainzClient::escapeLucene(artist));
    setStatus(QStringLiteral("Buscando el álbum «%1» en MusicBrainz…").arg(group.album.left(48)));
    QList<MbRelease> found;
    if (!m_client->searchReleases(q, 10, &found, &err, cancelled)) {
        res.error = isCancelled() ? QStringLiteral("Cancelado.") : err;
        return res;
    }
    if (isCancelled()) {
        res.error = QStringLiteral("Cancelado.");
        return res;
    }
    // Si no hay resultados con el artista (etiqueta erronea o ausente), reintentar sin el.
    if (found.isEmpty() && !artist.trimmed().isEmpty()) {
        const QString q2 = QStringLiteral("release:\"%1\"").arg(MusicBrainzClient::escapeLucene(group.album));
        QString err2;
        if (m_client->searchReleases(q2, 10, &found, &err2, cancelled)) {
            err.clear();
        } else if (isCancelled()) {
            res.error = QStringLiteral("Cancelado.");
            return res;
        }
    }

    const int localCount = static_cast<int>(group.local.size());
    QList<MbRelease> matching, others;
    for (const MbRelease &r : found) {
        if (r.trackCount() == localCount)
            matching << r;
        else
            others << r;
    }
    QList<MbRelease> toLoad = matching.isEmpty() ? others : matching;
    if (toLoad.size() > 5)
        toLoad = toLoad.mid(0, 5);

    QString lastErr;
    for (const MbRelease &shallow : toLoad) {
        if (isCancelled()) {
            res.error = QStringLiteral("Cancelado.");
            return res;
        }
        setStatus(QStringLiteral("Cargando «%1» (%2)…")
                      .arg(shallow.title.left(36),
                           shallow.date.isEmpty() ? QStringLiteral("sin fecha") : shallow.date));
        MbRelease full;
        QString lerr;
        if (!m_client->lookupRelease(shallow.id, &full, &lerr, cancelled)) {
            lastErr = lerr;
            if (isCancelled()) {
                res.error = QStringLiteral("Cancelado.");
                return res;
            }
            continue;
        }
        QString explain;
        const double score = scoreRelease(full, group, &explain);
        if (score < kCandidateMinScore)
            continue;
        MbCandidate c;
        c.source = MbCandidate::Source::ReleaseSearch;
        c.release = full;
        c.score = score;
        c.detailsLoaded = true;
        res.candidates << c;
    }
    finishConfidence(kReleaseThreshold);
    if (res.candidates.isEmpty()) {
        if (!lastErr.isEmpty())
            res.error = lastErr;
        else if (res.error.isEmpty())
            res.note = QStringLiteral("Sin coincidencias para este álbum.");
    }
    return res;
}

bool MusicBrainzService::manualSearchReleases(const QString &artist, const QString &album,
                                              const QString &barcode, int limit,
                                              QList<MbCandidate> *out, QString *error,
                                              const std::function<bool()> &cancelled)
{
    if (!out)
        return false;
    out->clear();
    const QString a = artist.trimmed();
    const QString al = album.trimmed();
    const QString bc = barcode.trimmed();

    QStringList clauses;
    if (!al.isEmpty())
        clauses << QStringLiteral("release:\"%1\"").arg(MusicBrainzClient::escapeLucene(al));
    if (!a.isEmpty())
        clauses << QStringLiteral("artist:\"%1\"").arg(MusicBrainzClient::escapeLucene(a));
    if (!bc.isEmpty()) {
        QString digits = bc;
        digits.remove(QLatin1Char(' '));
        digits.remove(QLatin1Char('-'));
        clauses << QStringLiteral("barcode:%1").arg(digits);
    }
    if (clauses.isEmpty()) {
        if (error)
            *error = QStringLiteral("Escribe al menos un campo para buscar: álbum, artista o código de barras.");
        return false;
    }

    QList<MbRelease> found;
    if (!m_client->searchReleases(clauses.join(QStringLiteral(" AND ")), qBound(1, limit, 25), &found, error, cancelled))
        return false;
    for (const MbRelease &r : found) {
        MbCandidate c;
        c.source = MbCandidate::Source::ManualRelease;
        c.release = r;
        c.detailsLoaded = false;
        out->append(c);
    }
    return true;
}

bool MusicBrainzService::manualSearchRecordings(const MbGroup &group, const QString &artist,
                                                const QString &title, const QString &album, int limit,
                                                QList<MbCandidate> *out, QString *error,
                                                const std::function<bool()> &cancelled)
{
    if (!out)
        return false;
    out->clear();
    const QString a = artist.trimmed();
    const QString t = title.trimmed();
    if (t.isEmpty()) {
        if (error)
            *error = QStringLiteral("Escribe el título de la pista para buscar por grabación.");
        return false;
    }
    const QString q = a.isEmpty()
                          ? QStringLiteral("recording:\"%1\"").arg(MusicBrainzClient::escapeLucene(t))
                          : QStringLiteral("recording:\"%1\" AND artist:\"%2\"")
                                .arg(MusicBrainzClient::escapeLucene(t), MusicBrainzClient::escapeLucene(a));

    QList<MbRecording> recs;
    if (!m_client->searchRecordings(q, qBound(1, limit, 25), &recs, error, cancelled))
        return false;

    MbGroup scoringGroup = group;
    if (!album.trimmed().isEmpty())
        scoringGroup.album = album.trimmed();
    scoringGroup.title = t;

    for (const MbRecording &rec : recs) {
        if (rec.releases.isEmpty())
            continue;
        const int ri = chooseReleaseForRecording(rec, album);
        if (ri < 0)
            continue;
        const MbRecordingRelease &rr = rec.releases.at(ri);
        MbCandidate c;
        c.source = MbCandidate::Source::ManualRecording;
        c.detailsLoaded = false;
        c.matchedRecordingId = rec.id;
        c.pendingReleaseId = rr.id;
        c.recordingTitle = rec.title;
        c.recordingArtist = rec.artistCredit;
        c.score = scoreRecording(rec, scoringGroup);
        c.release.id = rr.id;
        c.release.title = rr.title;
        c.release.date = rr.date;
        c.release.country = rr.country;
        c.release.totalTrackCount = rr.trackCount;
        c.release.artistCredit = rec.artistCredit;
        c.release.artistIds = rec.artistIds;
        out->append(c);
    }
    std::stable_sort(out->begin(), out->end(),
                     [](const MbCandidate &x, const MbCandidate &y) { return x.score > y.score; });
    return true;
}

bool MusicBrainzService::loadCandidateDetails(MbCandidate *candidate, const MbGroup &group,
                                              QString *error,
                                              const std::function<bool()> &cancelled)
{
    if (!candidate)
        return false;
    if (candidate->detailsLoaded)
        return true;
    const QString relId = !candidate->pendingReleaseId.isEmpty() ? candidate->pendingReleaseId : candidate->release.id;
    if (relId.isEmpty()) {
        if (error)
            *error = QStringLiteral("El resultado no tiene una edición asociada.");
        return false;
    }
    MbRelease rel;
    if (!m_client->lookupRelease(relId, &rel, error, cancelled))
        return false;
    candidate->release = rel;
    candidate->pendingReleaseId.clear();
    const QList<MbTrack> flat = rel.flatTracks();

    if (candidate->source == MbCandidate::Source::ManualRecording
        || !candidate->matchedRecordingId.isEmpty()) {
        int idx = -1;
        if (!candidate->matchedRecordingId.isEmpty()) {
            for (int i = 0; i < flat.size(); ++i) {
                if (flat.at(i).recordingId == candidate->matchedRecordingId) {
                    idx = i;
                    break;
                }
            }
        }
        if (idx < 0) {
            const QString want = !candidate->recordingTitle.isEmpty()
                                     ? candidate->recordingTitle
                                     : (group.local.isEmpty() ? QString() : group.local.first().title);
            double best = 0.0;
            for (int i = 0; i < flat.size(); ++i) {
                const double s = similarity(flat.at(i).title, want);
                if (s > best && s >= 0.80) {
                    best = s;
                    idx = i;
                }
            }
        }
        if (idx < 0) {
            if (error)
                *error = QStringLiteral("La edición encontrada no contiene esa grabación.");
            return false;
        }
        candidate->recordingTrackIndex = idx;
        candidate->matchedRecordingId = flat.at(idx).recordingId;
        if (candidate->recordingTitle.isEmpty())
            candidate->recordingTitle = flat.at(idx).title;
        candidate->score = qMax(candidate->score, scoreRelease(rel, group));
    } else {
        candidate->recordingTrackIndex = -1;
        candidate->score = scoreRelease(rel, group);
    }
    candidate->detailsLoaded = true;
    return true;
}

MbMappingResult MusicBrainzService::mapCandidate(const MbGroup &group, const MbCandidate &cand,
                                                 bool writeIds)
{
    MbMappingResult res;
    const int n = static_cast<int>(group.local.size());
    res.fields = group.local;
    res.mappedIndex = QList<int>(n, -1);
    const QList<MbTrack> flat = cand.release.flatTracks();
    if (n == 0 || flat.isEmpty())
        return res;

    const auto applyPair = [&](int localIdx, int flatIdx) {
        if (localIdx < 0 || localIdx >= n || flatIdx < 0 || flatIdx >= flat.size())
            return;
        const MbTrack &t = flat.at(flatIdx);
        const MbRelease &r = cand.release;
        TrackFields &f = res.fields[localIdx];
        if (!t.title.isEmpty())
            f.title = t.title;
        const QString trArtist = !t.artist.isEmpty() ? t.artist : r.artistCredit;
        if (!trArtist.isEmpty())
            f.artist = trArtist;
        if (!r.title.isEmpty())
            f.album = r.title;
        if (!r.artistCredit.isEmpty())
            f.albumArtist = r.artistCredit;
        if (r.year() > 0)
            f.year = r.year();

        int number = t.number > 0 ? t.number : t.position;
        int mediumTotal = 0;
        for (const MbMedium &m : r.media) {
            if (m.position == t.disc) {
                mediumTotal = m.trackCount > 0 ? m.trackCount : static_cast<int>(m.tracks.size());
                break;
            }
        }
        if (number > 0)
            f.track = number;
        if (mediumTotal <= 0)
            mediumTotal = static_cast<int>(flat.size());
        if (mediumTotal > 0)
            f.trackTotal = mediumTotal;
        if (t.disc > 0)
            f.disc = t.disc;
        f.discTotal = qMax(1, static_cast<int>(r.media.size()));

        if (writeIds) {
            f.mbRecordingId = t.recordingId;
            f.mbReleaseTrackId = t.releaseTrackId;
            f.mbReleaseId = r.id;
            f.mbArtistId = !t.artistIds.isEmpty() ? t.artistIds : r.artistIds;
            f.mbAlbumArtistId = r.artistIds;
            f.mbReleaseGroupId = r.releaseGroupId;
        }
        res.mappedIndex[localIdx] = flatIdx;
    };

    // Coincidencia por grabacion (busqueda de pista): una sola pista local.
    if (cand.recordingTrackIndex >= 0 && cand.recordingTrackIndex < flat.size()) {
        int localIdx = 0;
        if (n > 1) {
            double best = -1.0;
            for (int i = 0; i < n; ++i) {
                const double s = similarity(group.local.at(i).title, flat.at(cand.recordingTrackIndex).title);
                if (s > best) {
                    best = s;
                    localIdx = i;
                }
            }
        }
        applyPair(localIdx, cand.recordingTrackIndex);
        if (n > 1) {
            res.notes << QStringLiteral("La búsqueda por pista se aplica a la pista local «%1».")
                             .arg(group.local.at(localIdx).title);
        }
        return res;
    }

    // Emparejamiento por edicion completa.
    const QList<int> order = localOrder(group);
    if (n == flat.size()) {
        for (int k = 0; k < n; ++k)
            applyPair(order.at(k), k);
    } else if (n == 1) {
        double best = -1.0;
        int bestIdx = 0;
        for (int i = 0; i < flat.size(); ++i) {
            const double s = similarity(flat.at(i).title, group.local.at(0).title);
            if (s > best) {
                best = s;
                bestIdx = i;
            }
        }
        applyPair(0, bestIdx);
        if (flat.size() > 1) {
            res.notes << QStringLiteral("Se usa la pista %1 de la edición («%2»), la más parecida al título local.")
                             .arg(bestIdx + 1).arg(flat.at(bestIdx).title);
        }
    } else {
        const int m = qMin(n, static_cast<int>(flat.size()));
        for (int k = 0; k < m; ++k)
            applyPair(order.at(k), k);
        res.notes << QStringLiteral("La edición tiene %1 pista(s) y el grupo local %2; se emparejan por orden las %3 primeras.")
                         .arg(flat.size()).arg(n).arg(m);
    }
    return res;
}

QString MusicBrainzService::previewText(const MbGroup &group, const MbCandidate &cand,
                                        const MbOptions &options)
{
    const MbRelease &r = cand.release;
    const QList<MbTrack> flat = r.flatTracks();
    QString out;

    QString relLine = QStringLiteral("Edición: «%1» — %2").arg(r.title, r.artistCredit);
    QStringList meta;
    if (!r.date.isEmpty()) meta << r.date;
    if (!r.country.isEmpty()) meta << r.country;
    if (!r.label.isEmpty()) meta << r.label;
    if (!r.catalogNumber.isEmpty()) meta << r.catalogNumber;
    if (!r.barcode.isEmpty()) meta << QStringLiteral("código de barras %1").arg(r.barcode);
    if (!flat.isEmpty()) meta << QStringLiteral("%1 pista(s)").arg(flat.size());
    if (!meta.isEmpty())
        relLine += QStringLiteral(" (%1)").arg(meta.join(QStringLiteral(", ")));
    out += relLine + QLatin1Char('\n');

    if (cand.score > 0.0 && !cand.isManual())
        out += QStringLiteral("Confianza calculada: %1 %\n").arg(qRound(cand.score * 100));

    if (r.coverFront) {
        out += options.downloadCover
                   ? QStringLiteral("Portada: se descargará del Cover Art Archive.\n")
                   : QStringLiteral("Portada: disponible en Cover Art Archive (descarga desactivada en Ajustes).\n");
    } else {
        out += QStringLiteral("Portada: la edición no tiene portada en Cover Art Archive (se conserva la actual).\n");
    }
    if (!options.writeIds)
        out += QStringLiteral("IDs de MusicBrainz: no se escribirán (desactivado en Ajustes).\n");

    const MbMappingResult map = mapCandidate(group, cand, options.writeIds);
    for (const QString &note : map.notes)
        out += QStringLiteral("Nota: %1\n").arg(note);
    out += QLatin1Char('\n');

    const int n = static_cast<int>(group.local.size());
    for (int i = 0; i < n; ++i) {
        out += QStringLiteral("Pista %1 («%2»)\n").arg(i + 1).arg(group.local.at(i).title);
        if (map.mappedIndex.value(i, -1) < 0) {
            out += QStringLiteral("    sin correspondencia en esta edición (no se modifica)\n");
            continue;
        }
        const TrackFields &a = group.local.at(i);
        const TrackFields &b = map.fields.at(i);
        QStringList changes;
        const auto addText = [&](Field f) {
            const QString x = Fields::text(a, f);
            const QString y = Fields::text(b, f);
            if (x != y)
                changes << QStringLiteral("    %1: «%2» → «%3»").arg(Fields::label(f), x, y);
        };
        addText(Field::Title);
        addText(Field::Artist);
        addText(Field::Album);
        addText(Field::AlbumArtist);
        if (a.year != b.year)
            changes << QStringLiteral("    %1: «%2» → «%3»")
                           .arg(Fields::label(Field::Year),
                                a.year > 0 ? QString::number(a.year) : QStringLiteral("—"),
                                b.year > 0 ? QString::number(b.year) : QStringLiteral("—"));
        if (a.track != b.track)
            changes << QStringLiteral("    %1: «%2» → «%3»").arg(Fields::label(Field::Track),
                                a.track > 0 ? QString::number(a.track) : QStringLiteral("—"),
                                b.track > 0 ? QString::number(b.track) : QStringLiteral("—"));
        if (a.trackTotal != b.trackTotal)
            changes << QStringLiteral("    %1: «%2» → «%3»").arg(Fields::label(Field::TrackTotal),
                                a.trackTotal > 0 ? QString::number(a.trackTotal) : QStringLiteral("—"),
                                b.trackTotal > 0 ? QString::number(b.trackTotal) : QStringLiteral("—"));
        if (a.disc != b.disc)
            changes << QStringLiteral("    %1: «%2» → «%3»").arg(Fields::label(Field::Disc),
                                a.disc > 0 ? QString::number(a.disc) : QStringLiteral("—"),
                                b.disc > 0 ? QString::number(b.disc) : QStringLiteral("—"));
        if (a.discTotal != b.discTotal)
            changes << QStringLiteral("    %1: «%2» → «%3»").arg(Fields::label(Field::DiscTotal),
                                a.discTotal > 0 ? QString::number(a.discTotal) : QStringLiteral("—"),
                                b.discTotal > 0 ? QString::number(b.discTotal) : QStringLiteral("—"));
        if (a.mbRecordingId != b.mbRecordingId || a.mbReleaseTrackId != b.mbReleaseTrackId
            || a.mbReleaseId != b.mbReleaseId || a.mbArtistId != b.mbArtistId
            || a.mbAlbumArtistId != b.mbAlbumArtistId || a.mbReleaseGroupId != b.mbReleaseGroupId) {
            changes << (options.writeIds ? QStringLiteral("    IDs de MusicBrainz: se actualizarán")
                                         : QStringLiteral("    IDs de MusicBrainz: sin cambios"));
        }
        if (changes.isEmpty())
            out += QStringLiteral("    (sin cambios)\n");
        else
            out += changes.join(QLatin1Char('\n')) + QLatin1Char('\n');
    }
    if (r.coverFront && options.downloadCover)
        out += QStringLiteral("\nPortada: se descargará la imagen al aplicar.\n");
    return out;
}
