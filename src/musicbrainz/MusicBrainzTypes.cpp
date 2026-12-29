#include "musicbrainz/MusicBrainzTypes.h"

QString mbCreditText(const MbArtistCreditList &credits)
{
    QString out;
    for (const MbArtistCredit &c : credits) {
        out += c.name;
        out += c.joinPhrase;
    }
    return out;
}

QString mbCreditIds(const MbArtistCreditList &credits)
{
    QStringList ids;
    for (const MbArtistCredit &c : credits) {
        if (!c.artistId.isEmpty() && !ids.contains(c.artistId))
            ids << c.artistId;
    }
    return ids.join(QStringLiteral("; "));
}

QList<MbTrack> MbRelease::flatTracks() const
{
    QList<MbTrack> out;
    for (int mi = 0; mi < media.size(); ++mi) {
        const MbMedium &m = media.at(mi);
        const int discNo = m.position > 0 ? m.position : mi + 1;
        for (int ti = 0; ti < m.tracks.size(); ++ti) {
            MbTrack t = m.tracks.at(ti);
            if (t.disc <= 0)
                t.disc = discNo;
            if (t.position <= 0)
                t.position = ti + 1;
            out.append(t);
        }
    }
    return out;
}

int MbRelease::trackCount() const
{
    int n = 0;
    for (const MbMedium &m : media)
        n += static_cast<int>(m.tracks.size());
    if (n > 0)
        return n;
    if (totalTrackCount > 0)
        return totalTrackCount;
    for (const MbMedium &m : media)
        n += m.trackCount;
    return n;
}

int MbRelease::year() const
{
    const QString t = date.trimmed();
    for (int i = 0; i + 4 <= t.size(); ++i) {
        bool ok = true;
        for (int k = 0; k < 4; ++k) {
            if (!t[i + k].isDigit()) {
                ok = false;
                break;
            }
        }
        if (ok)
            return t.mid(i, 4).toInt();
    }
    return 0;
}

QString MbCandidate::displayTitle() const
{
    if (!recordingTitle.isEmpty() && !release.title.isEmpty())
        return recordingTitle + QStringLiteral(" — ") + release.title;
    if (!recordingTitle.isEmpty())
        return recordingTitle;
    return release.title;
}

QString MbCandidate::displayArtist() const
{
    return !recordingArtist.isEmpty() ? recordingArtist : release.artistCredit;
}

QString MbCandidate::displayAlbum() const
{
    return release.title;
}
