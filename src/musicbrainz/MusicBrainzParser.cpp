#include "musicbrainz/MusicBrainzParser.h"

#include <QJsonValue>

namespace {

QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isString() ? v.toString() : QString();
}

int integer(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isDouble())
        return static_cast<int>(v.toDouble());
    if (v.isString())
        return v.toString().toInt();
    return 0;
}

MbRecordingRelease recordingReleaseFromJson(const QJsonObject &o)
{
    MbRecordingRelease r;
    r.id = str(o, "id");
    r.title = str(o, "title");
    r.date = str(o, "date");
    r.country = str(o, "country");
    r.trackCount = integer(o, "track-count");
    return r;
}

MbTrack trackFromJson(const QJsonObject &o)
{
    MbTrack t;
    t.title = str(o, "title");
    t.releaseTrackId = str(o, "id");
    t.numberText = str(o, "number");
    t.number = t.numberText.toInt();
    t.position = integer(o, "position");
    t.lengthMs = integer(o, "length");

    const QJsonArray credits = o.value(QLatin1String("artist-credit")).toArray();
    if (!credits.isEmpty()) {
        const MbArtistCreditList list = MbParse::artistCredits(credits);
        t.artist = mbCreditText(list);
        t.artistIds = mbCreditIds(list);
    }

    const QJsonObject rec = o.value(QLatin1String("recording")).toObject();
    if (!rec.isEmpty()) {
        t.recordingId = str(rec, "id");
        if (t.lengthMs == 0)
            t.lengthMs = integer(rec, "length");
        if (t.title.isEmpty())
            t.title = str(rec, "title");
    }
    return t;
}

} // namespace

namespace MbParse {

QList<MbArtistCredit> artistCredits(const QJsonArray &arr)
{
    QList<MbArtistCredit> list;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        MbArtistCredit c;
        c.name = str(o, "name");
        c.joinPhrase = str(o, "joinphrase");
        c.artistId = str(o.value(QLatin1String("artist")).toObject(), "id");
        if (c.name.isEmpty())
            c.name = str(o.value(QLatin1String("artist")).toObject(), "name");
        list.append(c);
    }
    return list;
}

MbRelease releaseFromJson(const QJsonObject &o)
{
    MbRelease r;
    r.id = str(o, "id");
    r.title = str(o, "title");
    r.date = str(o, "date");
    r.country = str(o, "country");
    r.status = str(o, "status");
    r.packaging = str(o, "packaging");
    r.barcode = str(o, "barcode");
    r.disambiguation = str(o, "disambiguation");
    r.totalTrackCount = integer(o, "track-count");

    const MbArtistCreditList credits = artistCredits(o.value(QLatin1String("artist-credit")).toArray());
    r.artistCredit = mbCreditText(credits);
    r.artistIds = mbCreditIds(credits);

    const QJsonObject rg = o.value(QLatin1String("release-group")).toObject();
    r.releaseGroupId = str(rg, "id");
    r.releaseGroupTitle = str(rg, "title");

    const QJsonArray labelInfo = o.value(QLatin1String("label-info")).toArray();
    if (!labelInfo.isEmpty()) {
        const QJsonObject li = labelInfo.first().toObject();
        r.label = str(li.value(QLatin1String("label")).toObject(), "name");
        r.catalogNumber = str(li, "catalog-number");
    }

    r.coverFront = o.value(QLatin1String("cover-art-archive")).toObject()
                       .value(QLatin1String("front")).toBool();

    const QJsonArray media = o.value(QLatin1String("media")).toArray();
    for (const QJsonValue &mv : media) {
        const QJsonObject mo = mv.toObject();
        MbMedium m;
        m.position = integer(mo, "position");
        m.format = str(mo, "format");
        m.trackCount = integer(mo, "track-count");
        const QJsonArray tracks = mo.value(QLatin1String("tracks")).toArray();
        for (const QJsonValue &tv : tracks) {
            MbTrack t = trackFromJson(tv.toObject());
            t.disc = m.position;
            if (t.disc <= 0)
                t.disc = static_cast<int>(r.media.size()) + 1;
            m.tracks.append(t);
        }
        if (m.trackCount == 0 && !m.tracks.isEmpty())
            m.trackCount = static_cast<int>(m.tracks.size());
        r.media.append(m);
    }

    if (r.totalTrackCount == 0) {
        int n = 0;
        for (const MbMedium &m : r.media)
            n += m.trackCount;
        r.totalTrackCount = n;
    }
    return r;
}

QList<MbRelease> releaseSearchFromJson(const QJsonObject &o)
{
    QList<MbRelease> list;
    const QJsonArray arr = o.value(QLatin1String("releases")).toArray();
    for (const QJsonValue &v : arr)
        list.append(releaseFromJson(v.toObject()));
    return list;
}

QList<MbRecording> recordingSearchFromJson(const QJsonObject &o)
{
    QList<MbRecording> list;
    const QJsonArray arr = o.value(QLatin1String("recordings")).toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject ro = v.toObject();
        MbRecording rec;
        rec.id = str(ro, "id");
        rec.title = str(ro, "title");
        rec.lengthMs = integer(ro, "length");
        rec.mbScore = integer(ro, "score");
        const MbArtistCreditList credits = artistCredits(ro.value(QLatin1String("artist-credit")).toArray());
        rec.artistCredit = mbCreditText(credits);
        rec.artistIds = mbCreditIds(credits);
        const QJsonArray releases = ro.value(QLatin1String("releases")).toArray();
        for (const QJsonValue &rv : releases)
            rec.releases.append(recordingReleaseFromJson(rv.toObject()));
        list.append(rec);
    }
    return list;
}

} // namespace MbParse
