#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <QJsonDocument>
#include <QJsonObject>

#include "core/Exporter.h"
#include "core/TagIO.h"
#include "core/TrackFields.h"
#include "musicbrainz/MusicBrainzClient.h"
#include "musicbrainz/MusicBrainzParser.h"
#include "musicbrainz/MusicBrainzService.h"
#include "translit/JapaneseDetector.h"
#include "translit/KanaToRomaji.h"
#include "translit/Romanizer.h"

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QByteArray sha(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}

QByteArray tinyPng()
{
    // PNG 1x1 valido.
    return QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==");
}

QString describeDiffs(const TrackFields &want, const TrackFields &got)
{
    QStringList diffs;
    for (Field f : Fields::kText) {
        if (Fields::text(want, f) != Fields::text(got, f))
            diffs << QStringLiteral("%1: esperado «%2», leído «%3»")
                         .arg(Fields::label(f), Fields::text(want, f), Fields::text(got, f));
    }
    auto num = [&diffs](const char *name, int a, int b) {
        if (a != b)
            diffs << QStringLiteral("%1: esperado %2, leído %3").arg(QString::fromLatin1(name)).arg(a).arg(b);
    };
    num("year", want.year, got.year);
    num("track", want.track, got.track);
    num("trackTotal", want.trackTotal, got.trackTotal);
    num("disc", want.disc, got.disc);
    num("discTotal", want.discTotal, got.discTotal);
    if (want.cover != got.cover)
        diffs << QStringLiteral("cover: %1 bytes vs %2 bytes").arg(want.cover.size()).arg(got.cover.size());
    if (!want.cover.isEmpty() && want.coverMime != got.coverMime)
        diffs << QStringLiteral("coverMime: %1 vs %2").arg(want.coverMime, got.coverMime);
    auto id = [&diffs](const char *name, const QString &a, const QString &b) {
        if (a != b)
            diffs << QStringLiteral("%1: esperado «%2», leído «%3»").arg(QString::fromLatin1(name), a, b);
    };
    id("mbRecordingId", want.mbRecordingId, got.mbRecordingId);
    id("mbReleaseTrackId", want.mbReleaseTrackId, got.mbReleaseTrackId);
    id("mbReleaseId", want.mbReleaseId, got.mbReleaseId);
    id("mbArtistId", want.mbArtistId, got.mbArtistId);
    id("mbAlbumArtistId", want.mbAlbumArtistId, got.mbAlbumArtistId);
    id("mbReleaseGroupId", want.mbReleaseGroupId, got.mbReleaseGroupId);
    return diffs.join(QStringLiteral("; "));
}

QList<Track> makeLocalTracksFromRelease(const MbRelease &rel, const QString &dir)
{
    QList<Track> tracks;
    const QList<MbTrack> flat = rel.flatTracks();
    for (int i = 0; i < flat.size(); ++i) {
        Track t;
        t.filePath = dir + QStringLiteral("/%1.mp3").arg(i + 1, 2, 10, QLatin1Char('0'));
        t.current.title = flat.at(i).title;
        t.current.artist = QStringLiteral("米津玄師");
        t.current.album = QStringLiteral("STRAY SHEEP");
        t.current.albumArtist = QStringLiteral("米津玄師");
        t.current.track = i + 1;
        t.current.trackTotal = static_cast<int>(flat.size());
        t.current.disc = 1;
        t.current.discTotal = 1;
        t.original = t.current;
        t.durationMs = flat.at(i).lengthMs;
        tracks << t;
    }
    return tracks;
}

MbRelease loadReleaseFixture(const QString &name)
{
    QFile f(QStringLiteral(MM_TEST_DATA_DIR "/musicbrainz/") + name);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return MbParse::releaseFromJson(QJsonDocument::fromJson(f.readAll()).object());
}

} // namespace

class TestCore : public QObject {
    Q_OBJECT

private slots:
    void detector();
    void kana_data();
    void kana();
    void capitalization();
    void romanizer();
    void destinations();
    void mbParser();
    void mbGrouping();
    void mbScoringAndMapping();
    void mbLive();
    void exportAllFormats();
    void exportPreservesOriginalOnError();
};

void TestCore::detector()
{
    QVERIFY(!hasJapanese(QString()));
    QVERIFY(!hasJapanese(QStringLiteral("Lemon")));
    QVERIFY(!hasJapanese(QStringLiteral("Café 123!")));
    QVERIFY(hasJapanese(QStringLiteral("夜に駆ける")));
    QVERIFY(hasJapanese(QStringLiteral("ｱｲｳ"))); // katakana de ancho medio
    QVERIFY(hasJapanese(QStringLiteral("ﾆﾎﾝ")));

    JapaneseInfo i = detectJapanese(QStringLiteral("米津玄師"));
    QVERIFY(i.hasJapanese);
    QVERIFY(i.hasKanji);
    QVERIFY(!i.hasKana);

    i = detectJapanese(QStringLiteral("ヨル"));
    QVERIFY(i.hasJapanese);
    QVERIFY(i.hasKana);
    QVERIFY(!i.hasKanji);

    i = detectJapanese(QStringLiteral("夜に駆ける"));
    QVERIFY(i.hasKanji && i.hasKana);
}

void TestCore::kana_data()
{
    QTest::addColumn<int>("style");
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expected");

    const int ascii = static_cast<int>(RomanizationStyle::HepburnAscii);
    const int macron = static_cast<int>(RomanizationStyle::HepburnMacron);
    const int kunrei = static_cast<int>(RomanizationStyle::Kunrei);

    QTest::newRow("yorunikakeru") << ascii << QStringLiteral("ヨルニカケル") << QStringLiteral("yorunikakeru");
    QTest::newRow("tokyo-ascii") << ascii << QStringLiteral("トーキョー") << QStringLiteral("tokyo");
    QTest::newRow("tokyo-macron") << macron << QStringLiteral("トーキョー") << QStringLiteral("tōkyō");
    QTest::newRow("tokyo-kunrei") << kunrei << QStringLiteral("トーキョー") << QStringLiteral("tôkyô");
    QTest::newRow("koohii-ascii") << ascii << QStringLiteral("コーヒー") << QStringLiteral("kohi");
    QTest::newRow("koohii-macron") << macron << QStringLiteral("コーヒー") << QStringLiteral("kōhī");
    QTest::newRow("gakkou") << macron << QStringLiteral("ガッコー") << QStringLiteral("gakkō");
    QTest::newRow("matcha") << ascii << QStringLiteral("マッチャ") << QStringLiteral("matcha");
    QTest::newRow("shashin") << ascii << QStringLiteral("シャシン") << QStringLiteral("shashin");
    QTest::newRow("shashin-kunrei") << kunrei << QStringLiteral("シャシン") << QStringLiteral("syasin");
    QTest::newRow("shin'yo") << ascii << QStringLiteral("シンヨー") << QStringLiteral("shin'yo");
    QTest::newRow("shin'you") << ascii << QStringLiteral("しんよう") << QStringLiteral("shin'you");
    QTest::newRow("shin'you-macron") << macron << QStringLiteral("シンヨー") << QStringLiteral("shin'yō");
    QTest::newRow("kan'i") << ascii << QStringLiteral("カンイ") << QStringLiteral("kan'i");
    QTest::newRow("vaiorin") << ascii << QStringLiteral("ヴァイオリン") << QStringLiteral("vaiorin");
    QTest::newRow("ramen") << macron << QStringLiteral("ラーメン") << QStringLiteral("rāmen");
    QTest::newRow("kunrei-chi") << kunrei << QStringLiteral("チ") << QStringLiteral("ti");
    QTest::newRow("kunrei-tsu") << kunrei << QStringLiteral("ツ") << QStringLiteral("tu");
    QTest::newRow("kunrei-fu") << kunrei << QStringLiteral("フ") << QStringLiteral("hu");
    QTest::newRow("kunrei-ja") << kunrei << QStringLiteral("ジャ") << QStringLiteral("zya");
    QTest::newRow("hiragana") << ascii << QStringLiteral("よるにかける") << QStringLiteral("yorunikakeru");
    QTest::newRow("non-kana-passthrough") << ascii << QStringLiteral("ヨル、カケル！") << QStringLiteral("yoru、kakeru！");
    QTest::newRow("small-tsu-end") << ascii << QStringLiteral("ヨルッ") << QStringLiteral("yoru");
}

void TestCore::kana()
{
    QFETCH(int, style);
    QFETCH(QString, input);
    QFETCH(QString, expected);
    QCOMPARE(Kana::toRomaji(input, static_cast<RomanizationStyle>(style)), expected);
}

void TestCore::capitalization()
{
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("yoru ni kakeru"), Capitalization::FirstLetter),
             QStringLiteral("Yoru ni kakeru"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("yoru ni kakeru"), Capitalization::EachWord),
             QStringLiteral("Yoru Ni Kakeru"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("yoru ni kakeru"), Capitalization::None),
             QStringLiteral("yoru ni kakeru"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("shin'you"), Capitalization::EachWord),
             QStringLiteral("Shin'you"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("«yoru» ni"), Capitalization::FirstLetter),
             QStringLiteral("«Yoru» ni"));
}

void TestCore::romanizer()
{
    Romanizer r;
    QString err;
    QVERIFY2(r.init(QString::fromUtf8(MM_TEST_DICT_DIR), &err), qPrintable(err));
    QVERIFY(r.isReady());

    RomanizerOptions o; // Hepburn ASCII, primera letra
    QStringList warnings;

    QCOMPARE(r.romanize(QStringLiteral("夜に駆ける"), o, &warnings), QStringLiteral("Yoru ni kakeru"));
    QVERIFY(warnings.isEmpty());
    QCOMPARE(r.romanize(QStringLiteral("東京"), o), QStringLiteral("Tokyo"));
    QCOMPARE(r.romanize(QStringLiteral("今日はいい天気"), o), QStringLiteral("Kyo wa ii tenki"));
    QCOMPARE(r.romanize(QStringLiteral("Lemon"), o), QStringLiteral("Lemon"));
    QCOMPARE(r.romanize(QStringLiteral("Lemonの曲"), o), QStringLiteral("Lemon no kyoku"));
    QCOMPARE(r.romanize(QStringLiteral("東京2020"), o), QStringLiteral("Tokyo 2020"));
    QCOMPARE(r.romanize(QStringLiteral("夜に駆ける。"), o), QStringLiteral("Yoru ni kakeru."));
    QCOMPARE(r.romanize(QStringLiteral("「東京」"), o), QStringLiteral("「Tokyo」"));
    QCOMPARE(r.romanize(QStringLiteral("それはきっと、恋だった。"), o),
             QStringLiteral("Sore wa kitto, koidatta."));
    QCOMPARE(r.romanize(QStringLiteral("米津玄師 - Lemon"), o), QStringLiteral("Yonetsu genshi - Lemon"));
    QCOMPARE(r.romanize(QStringLiteral(""), o), QString());
    QCOMPARE(r.romanize(QStringLiteral("123 - ABC!"), o), QStringLiteral("123 - ABC!"));

    // Estilo con macrones.
    RomanizerOptions mac = o;
    mac.style = RomanizationStyle::HepburnMacron;
    QCOMPARE(r.romanize(QStringLiteral("東京"), mac), QStringLiteral("Tōkyō"));
    QCOMPARE(r.romanize(QStringLiteral("今日はいい天気"), mac), QStringLiteral("Kyō wa ii tenki"));

    // Capitalizar cada palabra.
    RomanizerOptions words = o;
    words.capitalization = Capitalization::EachWord;
    QCOMPARE(r.romanize(QStringLiteral("夜に駆ける"), words), QStringLiteral("Yoru Ni Kakeru"));

    // Sin capitalizar.
    RomanizerOptions none = o;
    none.capitalization = Capitalization::None;
    QCOMPARE(r.romanize(QStringLiteral("夜に駆ける"), none), QStringLiteral("yoru ni kakeru"));

    // Correcciones del usuario.
    RomanizerOptions corr = o;
    corr.corrections = { { QStringLiteral("米津玄師"), QStringLiteral("Kenshi Yonezu") } };
    QCOMPARE(r.romanize(QStringLiteral("米津玄師 - Lemon"), corr), QStringLiteral("Kenshi Yonezu - Lemon"));
    QCOMPARE(r.romanize(QStringLiteral("米津玄師の曲"), corr), QStringLiteral("Kenshi Yonezu no kyoku"));
    QCOMPARE(r.romanize(QStringLiteral("米津玄師"), corr), QStringLiteral("Kenshi Yonezu"));

    // Kanji sin lectura fiable: se conserva y se avisa.
    QStringList w2;
    const QString out = r.romanize(QStringLiteral("龘る"), o, &w2);
    QVERIFY2(!w2.isEmpty(), "se esperaba un aviso por el kanji desconocido");
    QVERIFY2(w2.first().contains(QStringLiteral("龘")), qPrintable(w2.join(QStringLiteral(" | "))));
    QVERIFY(out.startsWith(QStringLiteral("龘")));
    QVERIFY(out.endsWith(QStringLiteral("ru")));
}

void TestCore::destinations()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = QDir::cleanPath(dir.path());

    TrackFields f;
    f.title = QStringLiteral("Lemon");
    f.artist = QStringLiteral("米津玄師");
    f.album = QStringLiteral("STRAY SHEEP");
    f.albumArtist = QStringLiteral("米津玄師");
    f.genre = QStringLiteral("J-Pop");
    f.year = 2020;
    f.track = 4;
    f.trackTotal = 15;
    f.disc = 1;
    f.discTotal = 1;
    const QString srcRoot = root + "/src";
    const QString src = srcRoot + "/Lemon.flac";
    const QString srcSub = srcRoot + "/sub/Lemon.flac";

    // Valores por defecto: En esta carpeta + Artista/Album + "#. Titulo".
    ExportNaming n;
    QCOMPARE(n.mode, int(Export::OutputFolder));
    QCOMPARE(n.folderMode, int(Export::ArtistAlbum));
    QCOMPARE(n.nameMode, int(Export::TrackTitle));
    n.outputFolder = root + "/Convertidos";
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n),
             root + "/Convertidos/米津玄師/STRAY SHEEP/04. Lemon.flac");

    // Sin subcarpetas.
    n.folderMode = Export::NoFolders;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/Convertidos/04. Lemon.flac");

    // Artista/Album/Disco: solo anade "Disco N" si hay varios discos.
    n.folderMode = Export::ArtistAlbumDisc;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n),
             root + "/Convertidos/米津玄師/STRAY SHEEP/04. Lemon.flac");
    TrackFields multi = f;
    multi.disc = 2;
    multi.discTotal = 2;
    QCOMPARE(Export::destinationFor(src, srcRoot, multi, n),
             root + "/Convertidos/米津玄師/STRAY SHEEP/Disco 2/04. Lemon.flac");

    // Como en el origen: replica la subcarpeta relativa a la carpeta cargada.
    n.folderMode = Export::MirrorSource;
    QCOMPARE(Export::destinationFor(srcSub, srcRoot, f, n), root + "/Convertidos/sub/04. Lemon.flac");
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/Convertidos/04. Lemon.flac");
    QCOMPARE(Export::destinationFor(srcSub, QString(), f, n), root + "/Convertidos/04. Lemon.flac");

    // Estructura personalizada con marcadores y relleno.
    n.folderMode = Export::CustomFolders;
    n.folderTemplate = QStringLiteral("{year} - {album}/{disc}-{track:02}");
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n),
             root + "/Convertidos/2020 - STRAY SHEEP/1-04/04. Lemon.flac");
    // Un '/' dentro de un campo no crea niveles de carpeta.
    TrackFields slash = f;
    slash.artist = QStringLiteral("AC/DC");
    slash.albumArtist.clear();
    slash.album = QStringLiteral("Live/1979");
    slash.title = QStringLiteral("Back: Live?");
    slash.track = 1;
    n.folderTemplate = QStringLiteral("{artist}/{album}");
    n.nameMode = Export::TrackTitle;
    QCOMPARE(Export::destinationFor(src, srcRoot, slash, n),
             root + "/Convertidos/AC_DC/Live_1979/01. Back_ Live_.flac");

    // Modos de nombre de archivo.
    n.folderMode = Export::NoFolders;
    n.outputFolder = root + "/out";
    n.nameMode = Export::TrackTitle;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/04. Lemon.flac");
    n.nameMode = Export::TitleOnly;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/Lemon.flac");
    n.nameMode = Export::ArtistTitle;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/米津玄師 - Lemon.flac");
    n.nameMode = Export::TrackOriginalName;
    QCOMPARE(Export::destinationFor(root + "/src/01. song.flac", srcRoot, f, n),
             root + "/out/04. 01. song.flac");
    n.nameMode = Export::OriginalName;
    QCOMPARE(Export::destinationFor(root + "/src/01. song.flac", srcRoot, f, n),
             root + "/out/01. song.flac");
    n.nameMode = Export::OriginalNameWithSuffix;
    n.suffix = QStringLiteral(" [romaji]");
    QCOMPARE(Export::destinationFor(root + "/src/01. song.flac", srcRoot, f, n),
             root + "/out/01. song [romaji].flac");
    n.nameMode = Export::CustomName;
    n.nameTemplate = QStringLiteral("{track:02}. {artist} - {title}");
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/04. 米津玄師 - Lemon.flac");
    n.nameTemplate = QStringLiteral("{title}{suffix}");
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/Lemon [romaji].flac");
    n.nameTemplate = QStringLiteral("{track:03}_{disc:02}");
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), root + "/out/004_01.flac");

    // Junto al archivo original, con estructura de carpetas relativa a el.
    n.mode = Export::NextToOriginal;
    n.folderMode = Export::NoFolders;
    n.nameMode = Export::TrackTitle;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n), srcRoot + "/04. Lemon.flac");
    n.folderMode = Export::ArtistAlbum;
    QCOMPARE(Export::destinationFor(src, srcRoot, f, n),
             srcRoot + "/米津玄師/STRAY SHEEP/04. Lemon.flac");

    // Campos vacios: se omiten carpetas y prefijo; titulo vacio -> nombre original.
    n.mode = Export::OutputFolder;
    n.outputFolder = root + "/out";
    n.folderMode = Export::ArtistAlbum;
    n.nameMode = Export::TrackTitle;
    TrackFields empty;
    empty.title = QStringLiteral("Solo título");
    QCOMPARE(Export::destinationFor(root + "/src/x/song.mp3", root + "/src", empty, n),
             root + "/out/Solo título.mp3");
    TrackFields noTitle;
    noTitle.track = 3;
    QCOMPARE(Export::destinationFor(root + "/src/song.mp3", root + "/src", noTitle, n),
             root + "/out/03. song.mp3");

    // Plantillas y saneado.
    QCOMPARE(Export::expandTemplate(QStringLiteral("{track:02}. {artist} - {title} ({year}){suffix} [{orig}]"),
                                    f, root + "/src/Lemon.flac", QStringLiteral(" [romaji]")),
             QStringLiteral("04. 米津玄師 - Lemon (2020) [romaji] [Lemon]"));
    QCOMPARE(Export::expandTemplate(QStringLiteral("{disc:02}/{track:03}-{unknown}-{albumartist}"),
                                    f, src, QString()),
             QStringLiteral("01/004-{unknown}-米津玄師"));
    QCOMPARE(Export::expandTemplate(QStringLiteral("{track:02}. {title}"), empty, src, QString()),
             QStringLiteral(". Solo título"));

    QCOMPARE(Export::sanitizeComponent(QStringLiteral("AC/DC")), QStringLiteral("AC_DC"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("a:b*c?d\"e<f>g|h\\i")), QStringLiteral("a_b_c_d_e_f_g_h_i"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("  ...  "), QStringLiteral("fallback")), QStringLiteral("fallback"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("CON"), QStringLiteral("x")), QStringLiteral("_CON"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("con.txt"), QStringLiteral("x")), QStringLiteral("_con.txt"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("Título...")), QStringLiteral("Título"));
    QCOMPARE(Export::sanitizeComponent(QStringLiteral("a\nb\tc")), QStringLiteral("a_b_c"));
    QCOMPARE(Export::sanitizeComponent(QString(200, QLatin1Char('a')), QStringLiteral("x")).size(), 120);

    // Colisiones.
    const QString collSrc = root + "/a.mp3";
    {
        QFile cf(collSrc);
        QVERIFY(cf.open(QIODevice::WriteOnly));
        cf.write("x");
    }
    const QString cand = root + "/a [romaji].mp3";
    QSet<QString> reserved;

    QCOMPARE(Export::resolveDestination(cand, collSrc, 0, reserved), cand);
    QCOMPARE(Export::resolveDestination(cand, collSrc, 0, reserved), root + "/a [romaji] (2).mp3");
    QCOMPARE(Export::resolveDestination(cand, collSrc, 0, reserved), root + "/a [romaji] (3).mp3");
    QVERIFY(Export::resolveDestination(cand, collSrc, 1, reserved).isEmpty());
    // Si el destino coincide con el original, nunca se devuelve esa ruta.
    QCOMPARE(Export::resolveDestination(collSrc, collSrc, 0, reserved), root + "/a (2).mp3");
    QVERIFY(Export::resolveDestination(collSrc, collSrc, 2, reserved).isEmpty());
    // Sobrescribir un destino distinto si lo permite la politica.
    QCOMPARE(Export::resolveDestination(cand, collSrc, 2, reserved), cand);
}

void TestCore::mbParser()
{
    const QString dir = QStringLiteral(MM_TEST_DATA_DIR "/musicbrainz/");
    const auto load = [&dir](const QString &name, QJsonObject *out) -> bool {
        QFile f(dir + name);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        QJsonParseError pe;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject())
            return false;
        *out = doc.object();
        return true;
    };

    QJsonObject o;
    QVERIFY2(load(QStringLiteral("search_release_lemon.json"), &o), "falta search_release_lemon.json");
    const QList<MbRelease> lemon = MbParse::releaseSearchFromJson(o);
    QCOMPARE(lemon.size(), 3);
    const MbRelease &l0 = lemon.first();
    QCOMPARE(l0.id, QStringLiteral("dad6dbbe-68a8-4b31-8c60-2fd287360d50"));
    QCOMPARE(l0.title, QStringLiteral("Lemon"));
    QCOMPARE(l0.artistCredit, QStringLiteral("米津玄師"));
    QCOMPARE(l0.artistIds, QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046"));
    QCOMPARE(l0.totalTrackCount, 13);
    QCOMPARE(l0.year(), 2018);
    QCOMPARE(l0.country, QStringLiteral("JP"));
    QCOMPARE(l0.releaseGroupId, QStringLiteral("6821e0d9-cdf8-4430-a556-9e999708d6cd"));
    QVERIFY(l0.flatTracks().isEmpty()); // resultado de busqueda: sin pistas

    QVERIFY2(load(QStringLiteral("lookup_release_straysheep.json"), &o), "falta lookup_release_straysheep.json");
    const MbRelease ss = MbParse::releaseFromJson(o);
    QCOMPARE(ss.id, QStringLiteral("df0ebd2a-e7c5-4899-bdd0-c3a7ac437ec0"));
    QCOMPARE(ss.title, QStringLiteral("STRAY SHEEP"));
    QCOMPARE(ss.artistCredit, QStringLiteral("米津玄師"));
    QCOMPARE(ss.year(), 2020);
    QCOMPARE(ss.barcode, QStringLiteral("4547366465419"));
    QCOMPARE(ss.releaseGroupId, QStringLiteral("7bf1777c-48b4-491d-aaea-1405c8dd8845"));
    QCOMPARE(ss.releaseGroupTitle, QStringLiteral("STRAY SHEEP"));
    QVERIFY(!ss.coverFront);
    QCOMPARE(ss.media.size(), 1);
    QCOMPARE(ss.media.first().trackCount, 15);
    QCOMPARE(ss.media.first().format, QStringLiteral("Digital Media"));
    const QList<MbTrack> flat = ss.flatTracks();
    QCOMPARE(flat.size(), 15);
    QCOMPARE(flat.first().title, QStringLiteral("カムパネルラ"));
    QCOMPARE(flat.first().number, 1);
    QCOMPARE(flat.first().disc, 1);
    QCOMPARE(flat.first().lengthMs, 235720);
    QCOMPARE(flat.first().recordingId, QStringLiteral("58934a6e-de23-40f9-9fe0-92e445d6031c"));
    QCOMPARE(flat.first().releaseTrackId, QStringLiteral("7d562ac5-f241-41a5-a3df-b18b72782ff5"));
    QCOMPARE(flat.first().artist, QStringLiteral("米津玄師"));
    QCOMPARE(flat.first().artistIds, QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046"));

    QVERIFY2(load(QStringLiteral("search_recording_yoru.json"), &o), "falta search_recording_yoru.json");
    const QList<MbRecording> recs = MbParse::recordingSearchFromJson(o);
    QCOMPARE(recs.size(), 2);
    const MbRecording &r0 = recs.first();
    QCOMPARE(r0.id, QStringLiteral("8aa1b14d-3913-4e9c-a437-3038a3f76de2"));
    QCOMPARE(r0.title, QStringLiteral("夜に駆ける"));
    QCOMPARE(r0.artistCredit, QStringLiteral("米津玄師"));
    QCOMPARE(r0.mbScore, 100);
    QCOMPARE(r0.lengthMs, 295000);
    QCOMPARE(r0.releases.size(), 1);
    QCOMPARE(r0.releases.first().title, QStringLiteral("STRAY SHEEP"));
    QCOMPARE(r0.releases.first().id, QStringLiteral("df0ebd2a-e7c5-4899-bdd0-c3a7ac437ec0"));
    QCOMPARE(recs.at(1).artistCredit, QStringLiteral("別のアーティスト"));
    QCOMPARE(recs.at(1).artistIds, QStringLiteral("00000000-0000-0000-0000-000000000001"));
}

void TestCore::mbGrouping()
{
    const auto makeTrack = [](const QString &file, const QString &title, const QString &artist,
                              const QString &album, const QString &albumArtist, int trackNo, int dur) {
        Track t;
        t.filePath = file;
        t.current.title = title;
        t.current.artist = artist;
        t.current.album = album;
        t.current.albumArtist = albumArtist;
        t.current.track = trackNo;
        t.durationMs = dur;
        t.original = t.current;
        return t;
    };
    QList<Track> tracks;
    tracks << makeTrack(QStringLiteral("C:/musica/album/a.mp3"), QStringLiteral("Uno"), QStringLiteral("Artista"), QStringLiteral("Álbum X"), QStringLiteral("Artista"), 1, 200000);
    tracks << makeTrack(QStringLiteral("C:/musica/album/b.mp3"), QStringLiteral("Dos"), QStringLiteral("Artista"), QStringLiteral("Álbum X"), QStringLiteral("Artista"), 2, 210000);
    tracks << makeTrack(QStringLiteral("C:/musica/album/c.mp3"), QStringLiteral("Tres"), QString(), QStringLiteral("Álbum X"), QStringLiteral("Artista"), 3, 220000);
    tracks << makeTrack(QStringLiteral("C:/musica/sueltas/d.mp3"), QStringLiteral("Sola"), QStringLiteral("Otro"), QString(), QString(), 0, 180000);
    tracks << makeTrack(QStringLiteral("C:/musica/sueltas/e.mp3"), QStringLiteral("Otra"), QStringLiteral("Otro"), QString(), QString(), 0, 190000);

    const QList<MbGroup> groups = MusicBrainzService::groupRows(tracks, { 0, 1, 2, 3, 4 });
    QCOMPARE(groups.size(), 3);
    QCOMPARE(groups.at(0).rows, (QList<int>{ 0, 1, 2 }));
    QVERIFY(groups.at(0).isAlbum);
    QCOMPARE(groups.at(0).album, QStringLiteral("Álbum X"));
    QCOMPARE(groups.at(0).artist, QStringLiteral("Artista"));
    QVERIFY(groups.at(0).label().contains(QStringLiteral("3 pistas")));
    QCOMPARE(groups.at(1).rows, (QList<int>{ 3 }));
    QVERIFY(!groups.at(1).isAlbum);
    QCOMPARE(groups.at(2).rows, (QList<int>{ 4 }));
    QCOMPARE(groups.at(3 - 1).title, QStringLiteral("Otra"));

    // Una sola pista de un album se trata como pista (busqueda por grabacion).
    const QList<MbGroup> one = MusicBrainzService::groupRows(tracks, { 1 });
    QCOMPARE(one.size(), 1);
    QVERIFY(!one.first().isAlbum);
    QCOMPARE(one.first().title, QStringLiteral("Dos"));
    QCOMPARE(one.first().artist, QStringLiteral("Artista"));

    // Mismo album en otra carpeta no se mezcla.
    tracks << makeTrack(QStringLiteral("C:/otra/album/z.mp3"), QStringLiteral("Zeta"), QStringLiteral("Artista"), QStringLiteral("Álbum X"), QStringLiteral("Artista"), 4, 230000);
    const QList<MbGroup> split = MusicBrainzService::groupRows(tracks, { 0, 5 });
    QCOMPARE(split.size(), 2);
}

void TestCore::mbScoringAndMapping()
{
    const MbRelease rel = loadReleaseFixture(QStringLiteral("lookup_release_straysheep.json"));
    QVERIFY(!rel.id.isEmpty());
    const QList<MbTrack> flat = rel.flatTracks();
    QCOMPARE(flat.size(), 15);

    QCOMPARE(MusicBrainzService::similarity(QStringLiteral("夜に駆ける"), QStringLiteral("夜に駆ける！")), 1.0);
    QVERIFY(MusicBrainzService::similarity(QStringLiteral("Lemon"), QStringLiteral("Lemon")) == 1.0);
    QVERIFY(MusicBrainzService::similarity(QStringLiteral("Lemon"), QStringLiteral("STRAY SHEEP")) < 0.5);
    QVERIFY(MusicBrainzService::similarity(QStringLiteral("Álbum de prueba"), QStringLiteral("album de prueba")) == 1.0);

    // --- Grupo de album que coincide con la edicion ---
    const QList<Track> tracks = makeLocalTracksFromRelease(rel, QStringLiteral("C:/musica/STRAY SHEEP"));
    QList<int> allRows;
    for (int i = 0; i < tracks.size(); ++i)
        allRows << i;
    const QList<MbGroup> groups = MusicBrainzService::groupRows(tracks, allRows);
    QCOMPARE(groups.size(), 1);
    const MbGroup &group = groups.first();
    QVERIFY(group.isAlbum);
    QCOMPARE(group.local.size(), 15);

    QString explain;
    const double score = MusicBrainzService::scoreRelease(rel, group, &explain);
    QVERIFY2(score >= 0.95, qPrintable(QStringLiteral("score=%1 (%2)").arg(score).arg(explain)));

    // Un album con otro titulo puntua bajo.
    MbGroup otherGroup = group;
    otherGroup.album = QStringLiteral("Otro álbum completamente distinto");
    QVERIFY(MusicBrainzService::scoreRelease(rel, otherGroup) < 0.75);
    // Con menos pistas locales el recuento no coincide y baja mucho.
    MbGroup shortGroup = group;
    shortGroup.local = group.local.mid(0, 10);
    shortGroup.durationsMs = group.durationsMs.mid(0, 10);
    QVERIFY(MusicBrainzService::scoreRelease(rel, shortGroup) < 0.5);

    // --- Mapeo de la edicion completa ---
    MbCandidate cand;
    cand.source = MbCandidate::Source::ReleaseSearch;
    cand.release = rel;
    cand.score = score;
    cand.detailsLoaded = true;
    const MbMappingResult map = MusicBrainzService::mapCandidate(group, cand, true);
    QVERIFY(map.anyMapped());
    QCOMPARE(map.mappedCount(), 15);
    QCOMPARE(map.mappedIndex.at(0), 0);
    const TrackFields &m0 = map.fields.at(0);
    QCOMPARE(m0.title, QStringLiteral("カムパネルラ"));
    QCOMPARE(m0.artist, QStringLiteral("米津玄師"));
    QCOMPARE(m0.album, QStringLiteral("STRAY SHEEP"));
    QCOMPARE(m0.albumArtist, QStringLiteral("米津玄師"));
    QCOMPARE(m0.year, 2020);
    QCOMPARE(m0.track, 1);
    QCOMPARE(m0.trackTotal, 15);
    QCOMPARE(m0.disc, 1);
    QCOMPARE(m0.discTotal, 1);
    QCOMPARE(m0.mbRecordingId, QStringLiteral("58934a6e-de23-40f9-9fe0-92e445d6031c"));
    QCOMPARE(m0.mbReleaseTrackId, QStringLiteral("7d562ac5-f241-41a5-a3df-b18b72782ff5"));
    QCOMPARE(m0.mbReleaseId, rel.id);
    QCOMPARE(m0.mbArtistId, QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046"));
    QCOMPARE(m0.mbAlbumArtistId, QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046"));
    QCOMPARE(m0.mbReleaseGroupId, QStringLiteral("7bf1777c-48b4-491d-aaea-1405c8dd8845"));
    // No se tocan genero, comentario ni letra.
    QCOMPARE(map.fields.at(0).genre, group.local.at(0).genre);
    QCOMPARE(map.fields.at(0).lyrics, group.local.at(0).lyrics);

    // Sin escribir IDs.
    const MbMappingResult noIds = MusicBrainzService::mapCandidate(group, cand, false);
    QCOMPARE(noIds.fields.at(0).mbRecordingId, QString());
    QCOMPARE(noIds.fields.at(0).title, QStringLiteral("カムパネルラ"));

    // --- Grupo de una pista con coincidencia por grabacion ---
    Track single;
    single.filePath = QStringLiteral("C:/musica/STRAY SHEEP/yoru.mp3");
    single.current.title = QStringLiteral("夜に駆ける");
    single.current.artist = QStringLiteral("米津玄師");
    single.current.album = QStringLiteral("STRAY SHEEP");
    single.current.albumArtist = QStringLiteral("米津玄師");
    single.original = single.current;
    single.durationMs = 295000;
    const QList<MbGroup> singleGroups = MusicBrainzService::groupRows({ single }, { 0 });
    QCOMPARE(singleGroups.size(), 1);
    const MbGroup &sg = singleGroups.first();
    QVERIFY(!sg.isAlbum);

    MbRecording rec;
    rec.id = QStringLiteral("8aa1b14d-3913-4e9c-a437-3038a3f76de2");
    rec.title = QStringLiteral("夜に駆ける");
    rec.artistCredit = QStringLiteral("米津玄師");
    rec.artistIds = QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046");
    rec.mbScore = 100;
    rec.lengthMs = 295000;
    MbRecordingRelease rr;
    rr.id = rel.id;
    rr.title = QStringLiteral("STRAY SHEEP");
    rr.date = QStringLiteral("2020-08-05");
    rr.trackCount = 15;
    rec.releases << rr;
    const double recScore = MusicBrainzService::scoreRecording(rec, sg);
    QVERIFY2(recScore >= 0.95, qPrintable(QString::number(recScore)));

    MbRecording wrong = rec;
    wrong.title = QStringLiteral("全然違う曲");
    wrong.artistCredit = QStringLiteral("別の人");
    QVERIFY(MusicBrainzService::scoreRecording(wrong, sg) < 0.45);

    // Aplicar la pista 1 (カムパネルラ) como coincidencia por grabacion.
    MbCandidate recCand;
    recCand.source = MbCandidate::Source::RecordingSearch;
    recCand.release = rel;
    recCand.recordingTrackIndex = 0;
    recCand.matchedRecordingId = flat.at(0).recordingId;
    recCand.recordingTitle = flat.at(0).title;
    recCand.recordingArtist = flat.at(0).artist;
    recCand.score = 1.0;
    recCand.detailsLoaded = true;
    MbGroup sgLocal = sg;
    sgLocal.local[0].title = QStringLiteral("STRAY SHEEP (pista 1)");
    const MbMappingResult rm = MusicBrainzService::mapCandidate(sgLocal, recCand, true);
    QCOMPARE(rm.mappedCount(), 1);
    QCOMPARE(rm.fields.first().title, QStringLiteral("カムパネルラ"));
    QCOMPARE(rm.fields.first().mbRecordingId, flat.at(0).recordingId);
    const QString preview = MusicBrainzService::previewText(sgLocal, recCand, MbOptions{});
    QVERIFY(preview.contains(QStringLiteral("カムパネルラ")));
    QVERIFY(preview.contains(QStringLiteral("Edición: «STRAY SHEEP»")));
    QVERIFY(preview.contains(QStringLiteral("Portada:")));

    // --- Edicion con mas pistas que el grupo local: empareja por orden y avisa ---
    QList<Track> two = { tracks.at(0), tracks.at(1) };
    const MbGroup tg = MusicBrainzService::groupRows(two, { 0, 1 }).first();
    const MbMappingResult tm = MusicBrainzService::mapCandidate(tg, cand, true);
    QCOMPARE(tm.mappedCount(), 2);
    QVERIFY(!tm.notes.isEmpty());
    QCOMPARE(tm.fields.at(1).title, flat.at(1).title);
}

void TestCore::mbLive()
{
    if (qEnvironmentVariable("MM_LIVE_MB") != QLatin1String("1"))
        QSKIP("Prueba en vivo desactivada (define MM_LIVE_MB=1)");
    MusicBrainzClient client;
    client.setUserAgent(QStringLiteral("https://github.com/tuusuario/ModificadorDeMetadatos"));
    client.setMinIntervalMs(1100);
    client.setMaxRetries(8);
    QList<MbRelease> found;
    QString err;
    const bool ok = client.searchReleases(QStringLiteral("release:\"Lemon\" AND artist:\"米津玄師\""), 3, &found, &err);
    QVERIFY2(ok, qPrintable(err));
    QVERIFY(!found.isEmpty());
    MbRelease full;
    QVERIFY2(client.lookupRelease(found.first().id, &full, &err), qPrintable(err));
    QCOMPARE(full.title, found.first().title);
    QVERIFY(!full.flatTracks().isEmpty());

    // Busqueda automatica de un album completo con el mismo algoritmo que usa la app.
    const MbRelease fixture = loadReleaseFixture(QStringLiteral("lookup_release_straysheep.json"));
    const QList<Track> tracks = makeLocalTracksFromRelease(fixture, QStringLiteral("C:/musica/STRAY SHEEP"));
    QList<int> allRows;
    for (int i = 0; i < tracks.size(); ++i)
        allRows << i;
    const MbGroup group = MusicBrainzService::groupRows(tracks, allRows).first();
    MusicBrainzService service(&client);
    const MbGroupResult res = service.searchGroup(group);
    QVERIFY2(res.error.isEmpty(), qPrintable(res.error));
    QVERIFY(!res.candidates.isEmpty());
    QCOMPARE(res.candidates.first().release.title, QStringLiteral("STRAY SHEEP"));
    QCOMPARE(res.candidates.first().release.trackCount(), 15);
    QVERIFY2(res.candidates.first().score >= 0.90, qPrintable(QString::number(res.candidates.first().score)));

    // Portada (si la edicion elegida tiene portada en Cover Art Archive).
    MbRelease single;
    if (client.lookupRelease(QStringLiteral("b92cfc89-bb7e-47dd-948f-f125ed145370"), &single, &err) && single.coverFront) {
        QByteArray data;
        QString mime;
        QVERIFY2(client.downloadCover(single.id, &data, &mime, &err), qPrintable(err));
        QVERIFY(data.size() > 1000);
        QVERIFY(mime == QStringLiteral("image/jpeg") || mime == QStringLiteral("image/png"));
    }
}

void TestCore::exportAllFormats()
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible; se omite la prueba de formatos");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString srcDir = dir.path() + "/src";
    QVERIFY(QDir().mkpath(srcDir));

    struct Fmt {
        const char *ext;
        QStringList codecArgs;
    };
    const QList<Fmt> formats = {
        { "mp3",  { "-c:a", "libmp3lame", "-b:a", "64k" } },
        { "flac", { "-c:a", "flac" } },
        { "wav",  { "-c:a", "pcm_s16le" } },
        { "ogg",  { "-c:a", "libvorbis", "-q:a", "1" } },
        { "opus", { "-c:a", "libopus", "-b:a", "32k" } },
        { "m4a",  { "-c:a", "aac", "-b:a", "48k" } },
    };

    for (const Fmt &fmt : formats) {
        const QString ext = QString::fromLatin1(fmt.ext);
        const QString src = srcDir + "/prueba." + ext;

        QStringList args = { "-y", "-v", "error", "-f", "lavfi", "-i",
                             "sine=frequency=440:duration=0.25" };
        args += fmt.codecArgs;
        args << src;
        QProcess proc;
        proc.start(ffmpeg, args);
        QVERIFY2(proc.waitForFinished(30000), qPrintable("ffmpeg no terminó para " + ext));
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(ext + ": " + QString::fromUtf8(proc.readAllStandardError())));

        QString err;
        TrackFields initial;
        QVERIFY2(TagIO::read(src, ext, &initial, &err), qPrintable(ext + ": " + err));

        TrackFields target;
        target.title = QStringLiteral("夜に駆ける");
        target.artist = QStringLiteral("米津玄師");
        target.album = QStringLiteral("Álbum de prueba");
        target.albumArtist = QStringLiteral("Artista Álbum");
        target.composer = QStringLiteral("Compositor");
        target.genre = QStringLiteral("J-Pop");
        target.comment = QStringLiteral("Comentario con ñ y 漢字");
        target.lyrics = QStringLiteral("La la la");
        target.year = 2021;
        target.track = 3;
        target.trackTotal = 12;
        target.disc = 1;
        target.discTotal = 2;
        target.cover = tinyPng();
        target.coverMime = QStringLiteral("image/png");
        target.mbRecordingId = QStringLiteral("8aa1b14d-3913-4e9c-a437-3038a3f76de2");
        target.mbReleaseTrackId = QStringLiteral("7d562ac5-f241-41a5-a3df-b18b72782ff5");
        target.mbReleaseId = QStringLiteral("df0ebd2a-e7c5-4899-bdd0-c3a7ac437ec0");
        target.mbArtistId = QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046");
        target.mbAlbumArtistId = QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046");
        target.mbReleaseGroupId = QStringLiteral("7bf1777c-48b4-491d-aaea-1405c8dd8845");

        const QByteArray before = readAll(src);
        const QByteArray beforeHash = sha(before);

        ExportItem item;
        item.sourcePath = src;
        item.suffix = ext;
        item.destPath = srcDir + "/prueba [romaji]." + ext;
        item.original = initial;
        item.fields = target;

        ExportOutcome outcome;
        const bool ok = Export::exportOne(item, &outcome);
        QVERIFY2(ok, qPrintable(ext + ": " + outcome.message));
        QCOMPARE(outcome.status, ExportOutcome::Status::Ok);
        QVERIFY(!outcome.changedFields.isEmpty());

        // El original queda intacto (mismos bytes) y no quedan temporales.
        QCOMPARE(sha(readAll(src)), beforeHash);
        QVERIFY(!QFileInfo::exists(item.destPath + ".part"));
        QVERIFY(QFileInfo::exists(item.destPath));

        // El archivo nuevo tiene exactamente los campos pedidos.
        TrackFields got;
        QVERIFY2(TagIO::read(item.destPath, ext, &got, &err), qPrintable(ext + ": " + err));
        const QString diffs = describeDiffs(target, got);
        QVERIFY2(diffs.isEmpty(), qPrintable(ext + ": " + diffs));

        // El nombre del archivo nuevo se puede volver a exportar sin tocar el primero.
        ExportItem second = item;
        second.sourcePath = item.destPath;
        second.destPath = srcDir + "/prueba [romaji] 2." + ext;
        TrackFields target2 = target;
        target2.title = QStringLiteral("Yoru ni Kakeru");
        target2.cover.clear();
        target2.coverMime.clear();
        target2.comment.clear();
        target2.mbRecordingId = QStringLiteral("d88f3c5b-20ae-49cc-9626-ec7500ab3df1");
        target2.mbReleaseTrackId = QStringLiteral("11111111-2222-3333-4444-555555555555");
        second.original = got;
        second.fields = target2;
        ExportOutcome outcome2;
        QVERIFY2(Export::exportOne(second, &outcome2), qPrintable(ext + ": " + outcome2.message));
        TrackFields got2;
        QVERIFY2(TagIO::read(second.destPath, ext, &got2, &err), qPrintable(ext + ": " + err));
        const QString diffs2 = describeDiffs(target2, got2);
        QVERIFY2(diffs2.isEmpty(), qPrintable(ext + " (2): " + diffs2));
    }
}

void TestCore::exportPreservesOriginalOnError()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = dir.path() + "/roto.flac";
    {
        QFile f(src);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("esto no es un flac valido");
    }
    const QByteArray before = readAll(src);

    TrackFields target;
    target.title = QStringLiteral("Prueba");

    ExportItem item;
    item.sourcePath = src;
    item.suffix = QStringLiteral("flac");
    item.destPath = dir.path() + "/roto [romaji].flac";
    item.original = TrackFields();
    item.fields = target;

    ExportOutcome outcome;
    const bool ok = Export::exportOne(item, &outcome);
    QVERIFY(!ok);
    QCOMPARE(outcome.status, ExportOutcome::Status::Failed);
    QVERIFY(!outcome.message.isEmpty());
    QCOMPARE(readAll(src), before);
    QVERIFY(!QFileInfo::exists(item.destPath));
    QVERIFY(!QFileInfo::exists(item.destPath + ".part"));
}

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
