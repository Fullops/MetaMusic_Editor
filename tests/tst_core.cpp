#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "app/AppPaths.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <taglib/attachedpictureframe.h>
#include <taglib/commentsframe.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v1tag.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/opusfile.h>
#include <taglib/vorbisfile.h>
#include <taglib/wavfile.h>
#include <taglib/textidentificationframe.h>
#include <taglib/xiphcomment.h>

#include "app/ConfigTransfer.h"
#include "app/Settings.h"
#include "core/Converter.h"
#include "core/Exporter.h"
#include "core/ProjectFile.h"
#include "core/TagIO.h"
#include "core/TrackFields.h"
#include "musicbrainz/MusicBrainzClient.h"
#include "musicbrainz/MusicBrainzParser.h"
#include "musicbrainz/MusicBrainzService.h"
#include "translit/JapaneseDetector.h"
#include "translit/KanaToRomaji.h"
#include "translit/Romanizer.h"
#include "translit/GoogleRomanizer.h"
#include "core/ArtistNormalizer.h"
#include "translit/ArtistCredits.h"
#include "translit/EngineList.h"
#include "translit/RomanizationChain.h"

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>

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

    void initTestCase()
    {
        // Ajustes propios: nunca los de quien ejecuta las pruebas.
        static QTemporaryDir config;
        QVERIFY(config.isValid());
        AppPaths::setConfigDirOverride(config.path());
    }
    void detector();
    void kana_data();
    void kana();
    void capitalization();
    void romanizer();
    void googleRomanizer();
    void artistCredits_data();
    void artistCredits();
    void engineChain();
    void engineList();
    void artistNormalizer();
    void longPaths();
    void destinations();
    void mbParser();
    void mbGrouping();
    void mbScoringAndMapping();
    void mbLive();
    void exportAllFormats();
    void exportPreservesOriginalOnError();
    void writePreservesUntouchedTags();
    void writePreservesOtherFormats_data();
    void writePreservesOtherFormats();
    void destinationsNeverClobber();
    void revertRestoresOriginal();
    void conversionKeepsExtras();
    void configTransfer();
    void correctionsTransfer();
    void converterOptions();
    void convertReal();
    void convertErrors();
    void lazyCoversAndCache();
    void projectFileRoundTrip();
    void projectFileErrors();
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
             QStringLiteral("Yoru ni Kakeru"));
    const auto each = [](const char *s) {
        return Kana::applyCapitalization(QString::fromLatin1(s), Capitalization::EachWord);
    };
    QCOMPARE(each("ao"), QStringLiteral("Ao"));
    QCOMPARE(each("no"), QStringLiteral("No"));
    QCOMPARE(each("wa to ai"), QStringLiteral("Wa to Ai"));
    QCOMPARE(each("kimi kara nobara made"), QStringLiteral("Kimi kara Nobara made"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("yoru ni kakeru"), Capitalization::None),
             QStringLiteral("yoru ni kakeru"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("shin'you"), Capitalization::EachWord),
             QStringLiteral("Shin'you"));
    QCOMPARE(Kana::applyCapitalization(QStringLiteral("«yoru» ni"), Capitalization::FirstLetter),
             QStringLiteral("«Yoru» ni"));
}

void TestCore::artistCredits_data()
{
    QTest::addColumn<QString>("in");
    QTest::addColumn<QString>("out");
    const auto row = [](const char *name, const char *in, const char *out) {
        QTest::newRow(name) << QString::fromUtf8(in) << QString::fromUtf8(out);
    };
    row("sin cv", "ZINGS(仁淀ユウヤ)", "ZINGS(仁淀ユウヤ)");
    row("un personaje", "結愛せるふ(CV.稲垣 好)", "稲垣 好");
    row("varios personajes", "結愛せるふ(CV:稲垣 好)、須理出未来（CV：市ノ瀬加那）", "稲垣 好、市ノ瀬加那");
    row("grupo y personajes", "ZINGS(仁淀ユウヤ、吉野カズキ/CV.今井文也、堀江 瞬)", "ZINGS (今井文也、堀江 瞬)");
    row("grupo y voces", "結束バンド(CV.青山吉能、鈴代紗弓)", "結束バンド (青山吉能、鈴代紗弓)");
    row("dentro del grupo", "DIY部[せるふ(CV.稲垣好)、ぷりん(CV.佐倉綾音)]", "DIY部[稲垣好、佐倉綾音]");
    row("sin parentesis", "後藤ひとり CV:青山吉能、喜多郁代 CV 長谷川育美", "青山吉能、長谷川育美");
    row("latino", "Self Yua (CV. Konomi Inagaki) & Miku (cv Ayane Sakura)", "Konomi Inagaki & Ayane Sakura");
    row("cv dentro de palabra", "MCVeigh", "MCVeigh");
}

void TestCore::artistCredits()
{
    QFETCH(QString, in);
    QFETCH(QString, out);
    QCOMPARE(ArtistCredits::performers(in), out);
}

// Contra un servidor local que imita a Google.
void TestCore::engineChain()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    int status = 200;
    QByteArray body = R"([[[null,null,null,"google"]]])";
    int requests = 0;
    connect(&server, &QTcpServer::newConnection, this, [&]() {
        QTcpSocket *socket = server.nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, socket, [&, socket]() {
            if (!socket->readAll().contains("\r\n\r\n"))
                return;
            ++requests;
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nConnection: close\r\nContent-Length: "
                          + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    const auto configure = [&base](RomanizationChain &chain, const QStringList &engines) {
        return chain.configure({ EngineList::fromKeys(engines, engines), RomanizationStyle::HepburnAscii, base,
                                 QStringLiteral("Agente"), {}, QStringLiteral(MM_TEST_DICT_DIR) });
    };

    RomanizerOptions options;
    options.capitalization = Capitalization::EachWord;
    TrackFields t;
    t.title = QStringLiteral("東京の空");
    t.artist = QStringLiteral("結愛せるふ(CV.稲垣 好)");
    QString out;

    // El primer motor de la lista manda.
    RomanizationChain chain;
    QVERIFY(configure(chain, { QStringLiteral("googleWeb"), QStringLiteral("mecab") }));
    QVERIFY(chain.usesOnline());
    chain.beginOperation();
    QVERIFY(chain.convert(t, Field::Title, options, &out));
    QCOMPARE(out, QStringLiteral("Google"));

    // Si falla se omite y sigue el siguiente, sin volver a consultarlo.
    status = 429;
    QVERIFY(configure(chain, { QStringLiteral("googleWeb"), QStringLiteral("mecab") }));
    chain.beginOperation();
    requests = 0;
    QVERIFY(chain.convert(t, Field::Title, options, &out));
    QVERIFY2(out.startsWith(QStringLiteral("Tokyo")), qPrintable(out));
    // Del personaje con interprete solo queda quien interpreta.
    QVERIFY(chain.convert(t, Field::Artist, options, &out));
    QVERIFY2(out.startsWith(QStringLiteral("Inagaki")), qPrintable(out));
    QCOMPARE(requests, 1);
    QVERIFY(!chain.exhausted());
    QCOMPARE(chain.errors().size(), 1);
    QVERIFY(chain.errors().first().contains(QStringLiteral("429")));

    // Sin ningun otro motor, la operacion se da por agotada.
    QVERIFY(configure(chain, { QStringLiteral("googleWeb") }));
    chain.beginOperation();
    QVERIFY(!chain.convert(t, Field::Title, options, &out));
    QVERIFY(chain.exhausted());

    // MeCab primero: no hace falta consultar a Google.
    QVERIFY(configure(chain, { QStringLiteral("mecab"), QStringLiteral("googleWeb") }));
    chain.beginOperation();
    requests = 0;
    QVERIFY(chain.convert(t, Field::Title, options, &out));
    QCOMPARE(requests, 0);
}

void TestCore::engineList()
{
    const QList<EngineSetting> fresh = Settings().engines;
    QCOMPARE(EngineList::enabled(fresh), QStringList{ QStringLiteral("mecab") });

    const QList<EngineSetting> legacy = EngineList::fromSingle(RomanizationEngine::GoogleWeb);
    QCOMPARE(EngineList::enabled(legacy), QStringList{ QStringLiteral("googleWeb") });
    QCOMPARE(legacy.first().engine, RomanizationEngine::Local);

    const QList<EngineSetting> mixed = EngineList::fromKeys(
        { QStringLiteral("googleWeb"), QStringLiteral("nada"), QStringLiteral("googleWeb"), QStringLiteral("mecab") },
        {});
    QCOMPARE(mixed.first().engine, RomanizationEngine::GoogleWeb);
    QCOMPARE(mixed.at(1).engine, RomanizationEngine::Local);
    QCOMPARE(EngineList::enabled(mixed), QStringList{ QStringLiteral("mecab") });

    // Se guarda en la configuracion exportada y se leen las de antes.
    Settings s;
    s.engines = EngineList::fromKeys({ QStringLiteral("googleWeb"), QStringLiteral("mecab") },
                                     { QStringLiteral("googleWeb"), QStringLiteral("mecab") });
    QJsonObject doc = ConfigTransfer::settingsDocument(s);
    Settings read;
    QString error;
    QVERIFY2(ConfigTransfer::settingsFromJson(doc, &read, &error), qPrintable(error));
    QVERIFY(read.engines == s.engines);

    QJsonObject body = doc.value(QStringLiteral("settings")).toObject();
    body.remove(QStringLiteral("engines"));
    body.insert(QStringLiteral("google"), QJsonObject{ { QStringLiteral("engine"), 1 } });
    doc.insert(QStringLiteral("settings"), body);
    QVERIFY2(ConfigTransfer::settingsFromJson(doc, &read, &error), qPrintable(error));
    QCOMPARE(EngineList::enabled(read.engines), QStringList{ QStringLiteral("googleWeb") });
}

// Contra un servidor local que imita las respuestas: no se llama a Google.
void TestCore::googleRomanizer()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    int status = 200;
    QByteArray body;
    QByteArray received;
    int requests = 0;
    connect(&server, &QTcpServer::newConnection, this, [&]() {
        QTcpSocket *socket = server.nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, socket, [&, socket]() {
            received += socket->readAll();
            const int end = received.indexOf("\r\n\r\n");
            if (end < 0 || (received.startsWith("POST") && !received.endsWith('}')))
                return;
            ++requests;
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nConnection: close\r\nContent-Length: "
                          + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());

    GoogleRomanizer google;
    google.setWebDelayRange(0, 0);
    google.configure({ RomanizationEngine::GoogleWeb, RomanizationStyle::HepburnAscii,
                       base, QStringLiteral("AgentePrueba/1.0"), QString() });
    body = R"([[["Tokyo sky","東京の空",null,null,3],[null,null,null,"Tōkyō no sora"]],null,"ja"])";
    QString out;
    QVERIFY2(google.romanize(QStringLiteral("東京の空"), &out), qPrintable(google.lastError()));
    QCOMPARE(out, QStringLiteral("tokyo no sora"));
    QVERIFY(received.startsWith("GET /translate_a/single?"));
    QVERIFY(received.contains("User-Agent: AgentePrueba/1.0"));
    QVERIFY(received.contains("client=gtx") && received.contains("dt=rm") && received.contains("q=%E6%9D%B1"));

    // A traves de Romanizer: correcciones, puntuacion y mayusculas.
    Romanizer r;
    r.setBackend([&google](const QString &run, QString *romaji) { return google.romanize(run, romaji); });
    QVERIFY(r.isReady());
    RomanizerOptions options;
    QCOMPARE(r.romanize(QStringLiteral("Lemon - 東京の空"), options), QStringLiteral("Lemon - tokyo no sora"));
    QCOMPARE(requests, 1); // repetido: sale de la cache

    body = R"([[[null,null,null,"de~yuetto"]]])";
    QVERIFY(google.romanize(QStringLiteral("デュエット"), &out));
    QCOMPARE(out, QStringLiteral("dyuetto"));
    QCOMPARE(Kana::toRomaji(QStringLiteral("デュエット"), RomanizationStyle::HepburnAscii), QStringLiteral("dyuetto"));
    requests = 1;

    // Las correcciones van antes que el motor: no se consultan y no se retocan.
    RomanizerOptions fixed;
    fixed.capitalization = Capitalization::EachWord;
    fixed.corrections = { { QStringLiteral("堀江 瞬"), QStringLiteral("horie SHUN") },
                          { QStringLiteral("米津玄師"), QStringLiteral("Kenshi Yonezu") } };
    received.clear();
    const int asked = requests;
    QCOMPARE(r.romanize(QStringLiteral("米津玄師(堀江 瞬)"), fixed), QStringLiteral("Kenshi Yonezu (horie SHUN)"));
    QCOMPARE(requests, asked);

    // Un texto sin romanizacion no corta los siguientes.
    body = R"([[["x","々",null,null,3]],null,"ja"])";
    QStringList warnings;
    QCOMPARE(r.romanize(QStringLiteral("々"), options, &warnings), QStringLiteral("々"));
    QVERIFY(!google.failed());
    QCOMPARE(warnings, QStringList{ QStringLiteral("々") });
    body = R"([[[null,null,null,"sora"]]])";
    QCOMPARE(r.romanize(QStringLiteral("空"), options), QStringLiteral("Sora"));
    requests = 1;

    // Un 429 deja el texto como estaba y corta las peticiones siguientes.
    status = 429;
    received.clear();
    QCOMPARE(r.romanize(QStringLiteral("夜"), options), QStringLiteral("夜"));
    QVERIFY(google.failed());
    QVERIFY(google.lastError().contains(QStringLiteral("429")));
    r.romanize(QStringLiteral("朝"), options);
    QCOMPARE(requests, 2);

    // Sin URL o sin User-Agent no se consulta.
    for (const auto &missing : { qMakePair(QString(), QStringLiteral("Agente")), qMakePair(base, QString()) }) {
        GoogleRomanizer incomplete;
        incomplete.configure({ RomanizationEngine::GoogleWeb, RomanizationStyle::HepburnAscii,
                               missing.first, missing.second, QString() });
        QVERIFY(!incomplete.romanize(QStringLiteral("夜"), &out));
        QVERIFY(incomplete.lastError().contains(QStringLiteral("User-Agent")));
    }
    QCOMPARE(requests, 2);

    // Pausa entre canciones: no dentro de la misma, y se puede cancelar.
    GoogleRomanizer paced;
    paced.configure({ RomanizationEngine::GoogleWeb, RomanizationStyle::HepburnAscii, base, QStringLiteral("Agente"), QString() });
    paced.setWebDelayRange(300, 400);
    status = 200;
    body = R"([[[null,null,null,"a"]]])";
    QElapsedTimer clock;
    clock.start();
    received.clear();
    QVERIFY(paced.romanize(QStringLiteral("あ"), &out));
    const qint64 first = clock.restart();
    received.clear();
    QVERIFY(paced.romanize(QStringLiteral("え"), &out)); // misma cancion: seguida
    QVERIFY2(clock.restart() < 250, "no debe esperar dentro de una cancion");
    paced.beginTrack();
    received.clear();
    QVERIFY(paced.romanize(QStringLiteral("い"), &out));
    QVERIFY2(clock.elapsed() >= 250, qPrintable(QStringLiteral("%1 ms (primera %2)").arg(clock.elapsed()).arg(first)));
    const int before = requests;
    paced.beginTrack();
    paced.setCancelCheck([]() { return true; });
    QVERIFY(!paced.romanize(QStringLiteral("う"), &out));
    QVERIFY(paced.canceled() && paced.failed() && paced.lastError().isEmpty());
    QCOMPARE(requests, before);

    QVERIFY(!GoogleRomanizer::isAllowedUrl(QUrl(QStringLiteral("http://example.com/x"))));
    if (!GoogleRomanizer::cloudAvailable())
        return;

    google.configure({ RomanizationEngine::GoogleCloud, RomanizationStyle::HepburnMacron,
                       QString(), QString(), QStringLiteral("proyecto-prueba") });
    google.setCloudBaseUrl(base);
    google.setTokenProvider([](QString *) { return QStringLiteral("token-falso"); });
    status = 200;
    received.clear();
    body = R"({"romanizations":[{"romanizedText":"Yoru"}]})";
    QVERIFY2(google.romanize(QStringLiteral("夜"), &out), qPrintable(google.lastError()));
    QCOMPARE(out, QStringLiteral("yoru"));
    QVERIFY(received.startsWith("POST /v3/projects/proyecto-prueba/locations/global:romanizeText"));
    QVERIFY(received.contains("Authorization: Bearer token-falso"));
}

void TestCore::artistNormalizer()
{
    using namespace ArtistNormalizer;
    const auto q = [](const char *s) { return QString::fromUtf8(s); };
    QCOMPARE(key(q("Suzuki Airi")), key(q("airi  SUZUKI")));
    QCOMPARE(key(q("Shojo")), key(q("Shoujo")));
    QCOMPARE(key(q("Shojo")), key(q("Shōjo")));
    QVERIFY(key(q("Airi")) != key(q("Suzuki Airi")));
    QVERIFY(key(q("かき")) != key(q("がき"))); // el dakuten distingue

    const QString many = q("ZINGS (Niyodo Yuya, Yoshino Kazuki/CV. Imai Fumiya) feat. Airi Suzuki");
    QStringList names;
    for (const Span &s : split(many))
        names << many.mid(s.start, s.length);
    QCOMPARE(names, (QStringList{ q("ZINGS"), q("Niyodo Yuya"), q("Yoshino Kazuki"), q("Imai Fumiya"),
                                  q("Airi Suzuki") }));
    QCOMPARE(apply(many, { { q("Airi Suzuki"), q("Suzuki Airi") } }),
             q("ZINGS (Niyodo Yuya, Yoshino Kazuki/CV. Imai Fumiya) feat. Suzuki Airi"));

    const QStringList values{ q("Suzuki Airi"), q("Suzuki Airi"), q("Airi Suzuki / Yui"), q("Yuui"), q("Lisa") };
    const QList<Group> groups = analyze(values, {});
    QCOMPARE(groups.size(), 2);
    QCOMPARE(groups.at(0).proposed, q("Suzuki Airi"));
    QVERIFY(groups.at(1).proposed.isEmpty()); // empate Yui / Yuui

    // Un preferido manda, aunque la lista solo tenga la otra forma.
    const QList<Group> pref = analyze({ q("Airi Suzuki") }, { q("Suzuki Airi") });
    QCOMPARE(pref.size(), 1);
    QCOMPARE(pref.at(0).proposed, q("Suzuki Airi"));
    QVERIFY(analyze({ q("Suzuki Airi") }, { q("Suzuki Airi") }).isEmpty());

    QStringList preferred{ q("Airi Suzuki"), q("Lisa") };
    remember(preferred, q("Suzuki Airi"));
    QCOMPARE(preferred, (QStringList{ q("Lisa"), q("Suzuki Airi") }));
    QVERIFY(sameNames(q("Airi Suzuki, Lisa"), q("Suzuki Airi, LiSA")));
    QVERIFY(!sameNames(q("米津玄師"), q("Kenshi Yonezu")));
}

// Artista y album largos: la ruta del archivo nuevo pasa de 260 caracteres.
void TestCore::longPaths()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // En Linux cada nombre admite 255 bytes (un kana ocupa 3).
    const QString folder = dir.path() + QLatin1Char('/') + QString(200, QLatin1Char('a'))
                           + QLatin1Char('/') + QString(70, QChar(0x3042));
    QVERIFY(QDir().mkpath(folder));
    const QString path = folder + QStringLiteral("/cancion larga.flac");
    QVERIFY(path.size() > 260);
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/Lemon.flac"), path));
    QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));

    TrackFields fields;
    QString err;
    QVERIFY2(TagIO::read(path, QStringLiteral("flac"), &fields, &err), qPrintable(err));
    fields.title = QStringLiteral("Ruta larga");
    QVERIFY2(TagIO::write(path, QStringLiteral("flac"), fields, &err), qPrintable(err));
    TrackFields after;
    QVERIFY2(TagIO::read(path, QStringLiteral("flac"), &after, &err), qPrintable(err));
    QCOMPARE(after.title, fields.title);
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
    QCOMPARE(r.romanize(QStringLiteral("夜に駆ける"), words), QStringLiteral("Yoru ni Kakeru"));

    // Espaciado: parentesis, "CV." y un nombre que MeCab parte en dos.
    QCOMPARE(r.romanize(QStringLiteral("ZINGS(仁淀ユウヤ、吉野カズキ/CV.今井文也、堀江 瞬)"), words),
             QStringLiteral("ZINGS (Niyodo Yuya, Yoshino Kazuki/CV. Imai Fumiya, Horie Madoka)"));
    QCOMPARE(r.romanize(QStringLiteral("東京(Remix)版"), words), QStringLiteral("Tokyo (Remix) Ban"));
    QCOMPARE(r.romanize(QStringLiteral("Song(s) feat.X"), words), QStringLiteral("Song(S) Feat.X"));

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
    // (lote nuevo: dentro de un mismo lote nunca se repite un destino)
    QSet<QString> otherBatch;
    QCOMPARE(Export::resolveDestination(cand, collSrc, 2, otherBatch), cand);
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
    client.setUserAgent(QStringLiteral("https://github.com/Fullops/MetaMusic_Editor"));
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

void TestCore::configTransfer()
{
    Settings s;
    s.style = RomanizationStyle::HepburnMacron;
    s.capitalization = Capitalization::EachWord;
    s.omitReview = true;
    s.dictDir = QStringLiteral("/datos/diccionario");
    s.fontScale = 130;
    s.iconScale = 120;
    s.confirmRemoveFromList = false;
    s.autoSaveRecovery = false;
    for (Field f : Fields::kConvertible)
        s.setConvertField(f, f != Field::Composer);
    s.exportMode = 0;
    s.exportFolderMode = Export::MirrorSource;
    s.exportFolderTemplate = QStringLiteral("{year}/{album}");
    s.exportNameMode = Export::ArtistTitle;
    s.exportNameTemplate = QStringLiteral("{artist} - {title}");
    s.exportSuffix = QStringLiteral(" [x]");
    s.collision = 2;
    s.mbContact = QStringLiteral("https://example.org/contacto");
    s.mbAutoApply = false;
    s.mbDownloadCover = false;
    s.mbWriteIds = false;
    s.preferredNames = QStringList{ QStringLiteral("Suzuki Airi"), QStringLiteral("米津玄師") };
    s.ffmpegPath = QStringLiteral("/opt/bin/ffmpeg");
    s.convTarget = QStringLiteral("opus");
    s.convProfile = 2;
    s.convAdvanced = true;
    // Proyectos recientes: rutas locales, nunca se exportan.
    s.recentProjects = QStringList{ QStringLiteral("/ruta/reciente.mmproj") };
    // Rutas de ultima sesion: nunca se exportan.
    s.exportFolder = QStringLiteral("/ruta/local/salida");
    s.exportLastFileDir = QStringLiteral("/ruta/local/ultimo");
    s.lastOpenDir = QStringLiteral("/ruta/local/abrir");

    const QJsonObject doc = ConfigTransfer::settingsDocument(s);
    QCOMPARE(doc.value(QStringLiteral("app")).toString(), QStringLiteral("MetaMusicEditor"));
    QCOMPARE(doc.value(QStringLiteral("kind")).toString(), QStringLiteral("settings"));
    QCOMPARE(doc.value(QStringLiteral("format")).toInt(), 1);
    const QJsonObject body = doc.value(QStringLiteral("settings")).toObject();
    QVERIFY(body.contains(QStringLiteral("appearance")));
    QVERIFY(!body.value(QStringLiteral("export")).toObject().contains(QStringLiteral("folder")));
    QVERIFY(!body.value(QStringLiteral("export")).toObject().contains(QStringLiteral("lastFileDir")));
    QVERIFY(!body.value(QStringLiteral("general")).toObject().contains(QStringLiteral("lastOpenDir")));
    QVERIFY(!body.value(QStringLiteral("general")).toObject().contains(QStringLiteral("recentProjects")));
    QVERIFY(!body.contains(QStringLiteral("projects")));

    const auto sameExported = [](const Settings &a, const Settings &b) -> QString {
        QStringList d;
        if (a.style != b.style) d << QStringLiteral("style");
        if (a.capitalization != b.capitalization) d << QStringLiteral("capitalization");
        if (a.omitReview != b.omitReview) d << QStringLiteral("omitReview");
        if (a.dictDir != b.dictDir) d << QStringLiteral("dictDir");
        if (a.fontScale != b.fontScale) d << QStringLiteral("fontScale");
        if (a.iconScale != b.iconScale) d << QStringLiteral("iconScale");
        if (a.confirmRemoveFromList != b.confirmRemoveFromList) d << QStringLiteral("confirmRemoveFromList");
        if (a.autoSaveRecovery != b.autoSaveRecovery) d << QStringLiteral("autoSaveRecovery");
        for (Field f : Fields::kConvertible) {
            if (a.convertField(f) != b.convertField(f))
                d << (QStringLiteral("convert.") + Fields::key(f));
        }
        if (a.exportMode != b.exportMode) d << QStringLiteral("exportMode");
        if (a.exportFolderMode != b.exportFolderMode) d << QStringLiteral("exportFolderMode");
        if (a.exportFolderTemplate != b.exportFolderTemplate) d << QStringLiteral("exportFolderTemplate");
        if (a.exportNameMode != b.exportNameMode) d << QStringLiteral("exportNameMode");
        if (a.exportNameTemplate != b.exportNameTemplate) d << QStringLiteral("exportNameTemplate");
        if (a.exportSuffix != b.exportSuffix) d << QStringLiteral("exportSuffix");
        if (a.collision != b.collision) d << QStringLiteral("collision");
        if (a.mbContact != b.mbContact) d << QStringLiteral("mbContact");
        if (a.mbAutoApply != b.mbAutoApply) d << QStringLiteral("mbAutoApply");
        if (a.mbDownloadCover != b.mbDownloadCover) d << QStringLiteral("mbDownloadCover");
        if (a.preferredNames != b.preferredNames) d << QStringLiteral("preferredNames");
        if (a.mbWriteIds != b.mbWriteIds) d << QStringLiteral("mbWriteIds");
        if (a.convTarget != b.convTarget) d << QStringLiteral("convTarget");
        if (a.convProfile != b.convProfile) d << QStringLiteral("convProfile");
        if (a.convAdvanced != b.convAdvanced) d << QStringLiteral("convAdvanced");
        return d.join(QStringLiteral(", "));
    };

    // La ruta de FFmpeg es un programa que se ejecuta: ni se exporta ni se importa.
    QVERIFY(!body.value(QStringLiteral("conversion")).toObject().contains(QStringLiteral("ffmpegPath")));
    {
        QJsonObject conv = body.value(QStringLiteral("conversion")).toObject();
        conv.insert(QStringLiteral("ffmpegPath"), QStringLiteral("//servidor/recurso/malo.exe"));
        QJsonObject hostileBody = body;
        hostileBody.insert(QStringLiteral("conversion"), conv);
        QJsonObject hostile = doc;
        hostile.insert(QStringLiteral("settings"), hostileBody);
        Settings mine;
        mine.ffmpegPath = QStringLiteral("/mi/ffmpeg");
        QString e;
        QVERIFY2(ConfigTransfer::settingsFromJson(hostile, &mine, &e), qPrintable(e));
        QCOMPARE(mine.ffmpegPath, QStringLiteral("/mi/ffmpeg"));
    }

    // Ida y vuelta en memoria; las rutas locales del destino se conservan.
    Settings target;
    target.exportFolder = QStringLiteral("/otra/salida");
    target.exportLastFileDir = QStringLiteral("/otra/ultimo");
    target.lastOpenDir = QStringLiteral("/otra/abrir");
    QString err;
    QVERIFY2(ConfigTransfer::settingsFromJson(doc, &target, &err), qPrintable(err));
    QVERIFY2(sameExported(s, target).isEmpty(), qPrintable(sameExported(s, target)));
    QCOMPARE(target.exportFolder, QStringLiteral("/otra/salida"));
    QCOMPARE(target.exportLastFileDir, QStringLiteral("/otra/ultimo"));
    QCOMPARE(target.lastOpenDir, QStringLiteral("/otra/abrir"));

    // Ida y vuelta a disco.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + "/sub/carpeta/config.json";
    QVERIFY2(ConfigTransfer::exportSettings(path, s, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(path));
    Settings fromFile;
    QVERIFY2(ConfigTransfer::importSettings(path, &fromFile, &err), qPrintable(err));
    QVERIFY2(sameExported(s, fromFile).isEmpty(), qPrintable(sameExported(s, fromFile)));

    // Validaciones: ningun error debe modificar el destino.
    const QJsonObject before = ConfigTransfer::settingsDocument(target);
    const auto rejected = [&](const QJsonObject &bad, const QString &expectedFragment = QString()) {
        Settings unchanged = target;
        QString e;
        const bool ok = ConfigTransfer::settingsFromJson(bad, &unchanged, &e);
        QVERIFY2(!ok, "se esperaba que la configuracion fuese rechazada");
        QVERIFY2(!e.isEmpty(), "se esperaba un mensaje de error");
        if (!expectedFragment.isEmpty())
            QVERIFY2(e.contains(expectedFragment), qPrintable(e));
        QVERIFY(ConfigTransfer::settingsDocument(unchanged).value(QStringLiteral("settings"))
                == ConfigTransfer::settingsDocument(target).value(QStringLiteral("settings")));
    };

    {
        QJsonObject bad = doc;
        bad.insert(QStringLiteral("app"), QStringLiteral("OtraApp"));
        rejected(bad, QStringLiteral("MetaMusic Editor"));
    }
    {
        QJsonObject bad = doc;
        bad.insert(QStringLiteral("format"), 99);
        rejected(bad, QStringLiteral("formato"));
    }
    {
        QJsonObject bad = doc;
        bad.remove(QStringLiteral("settings"));
        rejected(bad, QStringLiteral("settings"));
    }
    {
        QJsonObject bad = doc;
        QJsonObject b = body;
        QJsonObject appearance = b.value(QStringLiteral("appearance")).toObject();
        appearance.insert(QStringLiteral("fontScale"), QStringLiteral("grande"));
        b.insert(QStringLiteral("appearance"), appearance);
        bad.insert(QStringLiteral("settings"), b);
        rejected(bad, QStringLiteral("fontScale"));
    }
    {
        QJsonObject bad = doc;
        QJsonObject b = body;
        QJsonObject appearance = b.value(QStringLiteral("appearance")).toObject();
        appearance.insert(QStringLiteral("fontScale"), 500);
        b.insert(QStringLiteral("appearance"), appearance);
        bad.insert(QStringLiteral("settings"), b);
        rejected(bad, QStringLiteral("fontScale"));
    }
    {
        QJsonObject bad = doc;
        QJsonObject b = body;
        QJsonObject conversion = b.value(QStringLiteral("conversion")).toObject();
        conversion.insert(QStringLiteral("target"), QStringLiteral("aac"));
        b.insert(QStringLiteral("conversion"), conversion);
        bad.insert(QStringLiteral("settings"), b);
        rejected(bad, QStringLiteral("target"));
    }
    {
        QJsonObject bad = doc;
        QJsonObject b = body;
        QJsonObject general = b.value(QStringLiteral("general")).toObject();
        general.insert(QStringLiteral("romanStyle"), 7);
        b.insert(QStringLiteral("general"), general);
        bad.insert(QStringLiteral("settings"), b);
        rejected(bad);
    }

    // Archivos invalidos y errores de disco.
    const QString badJson = dir.path() + "/malo.json";
    {
        QFile f(badJson);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ esto no es json");
    }
    Settings unchanged = target;
    QVERIFY(!ConfigTransfer::importSettings(badJson, &unchanged, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(unchanged.fontScale, target.fontScale);
    QVERIFY(!ConfigTransfer::importSettings(dir.path() + "/no existe.json", &unchanged, &err));

    // Un bloque vacio es valido y conserva los valores actuales.
    QJsonObject emptyDoc;
    emptyDoc.insert(QStringLiteral("app"), QStringLiteral("MetaMusicEditor"));
    emptyDoc.insert(QStringLiteral("format"), 1);
    emptyDoc.insert(QStringLiteral("settings"), QJsonObject());
    Settings kept = target;
    QVERIFY2(ConfigTransfer::settingsFromJson(emptyDoc, &kept, &err), qPrintable(err));
    QVERIFY(sameExported(kept, target).isEmpty());
    Q_UNUSED(before);
}

void TestCore::correctionsTransfer()
{
    using List = QList<QPair<QString, QString>>;
    const List list = {
        { QStringLiteral("米津玄師"), QStringLiteral("Kenshi Yonezu") },
        { QStringLiteral("東京, 日本"), QStringLiteral("Tokyo, \"Japan\"") },
        { QStringLiteral("a\nb"), QStringLiteral("c\r\nd") },
        { QStringLiteral("A"), QStringLiteral("B") },
    };
    const auto same = [](const List &a, const List &b) {
        if (a.size() != b.size())
            return false;
        for (int i = 0; i < a.size(); ++i) {
            if (a.at(i).first != b.at(i).first || a.at(i).second != b.at(i).second)
                return false;
        }
        return true;
    };

    // Documento JSON con cabecera.
    const QJsonObject doc = ConfigTransfer::correctionsDocument(list);
    QCOMPARE(doc.value(QStringLiteral("app")).toString(), QStringLiteral("MetaMusicEditor"));
    QCOMPARE(doc.value(QStringLiteral("kind")).toString(), QStringLiteral("corrections"));
    List out;
    QString err;
    QVERIFY2(ConfigTransfer::correctionsFromJson(QJsonDocument(doc), &out, &err), qPrintable(err));
    QVERIFY2(same(out, list), "JSON en memoria no coincide");

    // Formato antiguo: array simple (corrections.json).
    QJsonArray legacy;
    QJsonObject one;
    one.insert(QStringLiteral("from"), QStringLiteral("漢字"));
    one.insert(QStringLiteral("to"), QStringLiteral("kanji"));
    legacy.append(one);
    QVERIFY(ConfigTransfer::correctionsFromJson(QJsonDocument(legacy), &out, &err));
    QCOMPARE(out.size(), 1);
    QCOMPARE(out.first().second, QStringLiteral("kanji"));

    // Errores de validacion.
    {
        QJsonObject bad = doc;
        bad.insert(QStringLiteral("app"), QStringLiteral("Otra"));
        QVERIFY(!ConfigTransfer::correctionsFromJson(QJsonDocument(bad), &out, &err));
        bad = doc;
        bad.insert(QStringLiteral("format"), 42);
        QVERIFY(!ConfigTransfer::correctionsFromJson(QJsonDocument(bad), &out, &err));
        QJsonArray arr;
        arr.append(QStringLiteral("no es objeto"));
        QJsonObject holder = doc;
        holder.insert(QStringLiteral("corrections"), arr);
        QVERIFY(!ConfigTransfer::correctionsFromJson(QJsonDocument(holder), &out, &err));
        QJsonObject missingFrom;
        missingFrom.insert(QStringLiteral("to"), QStringLiteral("x"));
        arr = QJsonArray{ missingFrom };
        holder.insert(QStringLiteral("corrections"), arr);
        QVERIFY(!ConfigTransfer::correctionsFromJson(QJsonDocument(holder), &out, &err));
        QJsonObject emptyFrom;
        emptyFrom.insert(QStringLiteral("from"), QStringLiteral("   "));
        emptyFrom.insert(QStringLiteral("to"), QStringLiteral("x"));
        arr = QJsonArray{ emptyFrom };
        holder.insert(QStringLiteral("corrections"), arr);
        QVERIFY(!ConfigTransfer::correctionsFromJson(QJsonDocument(holder), &out, &err));
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // JSON a disco y vuelta.
    const QString jsonPath = dir.path() + "/correcciones.json";
    QVERIFY2(ConfigTransfer::exportCorrectionsJson(jsonPath, list, &err), qPrintable(err));
    out.clear();
    QVERIFY2(ConfigTransfer::importCorrections(jsonPath, &out, &err), qPrintable(err));
    QVERIFY2(same(out, list), "JSON en disco no coincide");

    // CSV (UTF-8 con BOM, comillas, comas y saltos de linea).
    const QString csvPath = dir.path() + "/correcciones.csv";
    QVERIFY2(ConfigTransfer::exportCorrectionsCsv(csvPath, list, &err), qPrintable(err));
    const QByteArray csvBytes = readAll(csvPath);
    QVERIFY(csvBytes.startsWith("\xEF\xBB\xBF"));
    QVERIFY(csvBytes.contains("from,to"));
    out.clear();
    QVERIFY2(ConfigTransfer::importCorrections(csvPath, &out, &err), qPrintable(err));
    QVERIFY2(same(out, list), "CSV no coincide");

    // CSV sin cabecera y con cabecera en espanol.
    QVERIFY(ConfigTransfer::parseCorrectionsCsv("米津玄師,Kenshi Yonezu\r\nA,B\r\n", &out, &err));
    QCOMPARE(out.size(), 2);
    QCOMPARE(out.at(0).first, QStringLiteral("米津玄師"));
    QVERIFY(ConfigTransfer::parseCorrectionsCsv("Japonés,Romaji\n漢字,kanji\n", &out, &err));
    QCOMPARE(out.size(), 1);
    QCOMPARE(out.first().second, QStringLiteral("kanji"));
    // Solo cabecera: lista vacia valida.
    QVERIFY(ConfigTransfer::parseCorrectionsCsv("from,to\n", &out, &err));
    QVERIFY(out.isEmpty());

    // CSV invalidos.
    QVERIFY(!ConfigTransfer::parseCorrectionsCsv(QByteArray(), &out, &err));
    QVERIFY(!err.isEmpty());
    QVERIFY(!ConfigTransfer::parseCorrectionsCsv("from,to\n\"sin cerrar,x\n", &out, &err));
    QVERIFY(!ConfigTransfer::parseCorrectionsCsv("a,b,c\n", &out, &err));
    QVERIFY(!ConfigTransfer::parseCorrectionsCsv("from,to\n,x\n", &out, &err));

    // JSON invalido en disco.
    const QString badPath = dir.path() + "/malo.json";
    {
        QFile f(badPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ roto");
    }
    QVERIFY(!ConfigTransfer::importCorrections(badPath, &out, &err));
    const QString emptyPath = dir.path() + "/vacio.csv";
    {
        QFile f(emptyPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
    }
    QVERIFY(!ConfigTransfer::importCorrections(emptyPath, &out, &err));

    // Fusion: reemplazar y anadir con eliminacion de duplicados.
    const List existing = {
        { QStringLiteral("A"), QStringLiteral("a") },
        { QStringLiteral("B"), QStringLiteral("b") },
        { QStringLiteral("A"), QStringLiteral("a2") }, // duplicado: gana el ultimo
    };
    const List imported = {
        { QStringLiteral("B"), QStringLiteral("bb") },
        { QStringLiteral("C"), QStringLiteral("c") },
        { QStringLiteral("C"), QStringLiteral("cc") }, // duplicado dentro de lo importado
        { QStringLiteral("   "), QStringLiteral("ignorar") },
    };
    const List replaced = ConfigTransfer::mergeCorrections(existing, imported, true);
    QCOMPARE(replaced.size(), 2);
    QCOMPARE(replaced.at(0).first, QStringLiteral("B"));
    QCOMPARE(replaced.at(0).second, QStringLiteral("bb"));
    QCOMPARE(replaced.at(1).first, QStringLiteral("C"));
    QCOMPARE(replaced.at(1).second, QStringLiteral("cc"));

    const List appended = ConfigTransfer::mergeCorrections(existing, imported, false);
    QCOMPARE(appended.size(), 3);
    QCOMPARE(appended.at(0).first, QStringLiteral("A"));
    QCOMPARE(appended.at(0).second, QStringLiteral("a2"));
    QCOMPARE(appended.at(1).first, QStringLiteral("B"));
    QCOMPARE(appended.at(1).second, QStringLiteral("b")); // las existentes se conservan
    QCOMPARE(appended.at(2).first, QStringLiteral("C"));
    QCOMPARE(appended.at(2).second, QStringLiteral("c"));
}

void TestCore::converterOptions()
{
    QCOMPARE(Converter::targetFormats(),
             (QStringList{ QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
                           QStringLiteral("ogg"), QStringLiteral("opus"), QStringLiteral("m4a") }));
    for (const QString &t : Converter::targetFormats())
        QVERIFY(Converter::isTargetFormat(t));
    QVERIFY(!Converter::isTargetFormat(QStringLiteral("mp4")));
    QVERIFY(!Converter::isTargetFormat(QStringLiteral("aac")));
    QCOMPARE(Converter::displayName(QStringLiteral("m4a")), QStringLiteral("M4A (AAC)"));

    QVERIFY(Converter::isSameFormat(QStringLiteral("mp3"), QStringLiteral("mp3")));
    QVERIFY(Converter::isSameFormat(QStringLiteral("MP3"), QStringLiteral("mp3")));
    QVERIFY(Converter::isSameFormat(QStringLiteral("m4a"), QStringLiteral("m4a")));
    QVERIFY(Converter::isSameFormat(QStringLiteral("mp4"), QStringLiteral("m4a")));
    QVERIFY(!Converter::isSameFormat(QStringLiteral("mp3"), QStringLiteral("flac")));
    QVERIFY(!Converter::isSameFormat(QStringLiteral("ogg"), QStringLiteral("opus")));
    QVERIFY(Converter::isLosslessFormat(QStringLiteral("flac")) && Converter::isLosslessFormat(QStringLiteral("wav")));
    QVERIFY(Converter::isLossyFormat(QStringLiteral("mp3")) && Converter::isLossyFormat(QStringLiteral("ogg"))
            && Converter::isLossyFormat(QStringLiteral("opus")) && Converter::isLossyFormat(QStringLiteral("m4a")));
    QVERIFY(!Converter::isLosslessFormat(QStringLiteral("mp3")));

    // --- Perfiles simplificados: maxima calidad real ---
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("mp3"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("mp3"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("mp3"), 2);
        QCOMPARE(p0.bitrateKbps, 320);
        QCOMPARE(p1.bitrateKbps, 192);
        QCOMPARE(p2.bitrateKbps, 128);
        QVERIFY(!p0.vbr);
        QVERIFY2(Converter::ffmpegArguments(p0).contains(QStringLiteral("320k")), "mp3 max debe pedir 320k");
        QVERIFY(Converter::ffmpegArguments(p0).contains(QStringLiteral("libmp3lame")));
        QVERIFY(Converter::ffmpegArguments(p1).contains(QStringLiteral("192k")));
        QVERIFY(Converter::ffmpegArguments(p2).contains(QStringLiteral("128k")));
        QVERIFY(Converter::profileSummary(QStringLiteral("mp3"), 0).contains(QStringLiteral("320")));
        QCOMPARE(Converter::profileLabels(QStringLiteral("mp3")).first(), QStringLiteral("Máxima calidad"));
    }
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("ogg"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("ogg"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("ogg"), 2);
        QCOMPARE(p0.vorbisQuality, 10);
        QCOMPARE(p1.vorbisQuality, 6);
        QCOMPARE(p2.vorbisQuality, 3);
        const QStringList a0 = Converter::ffmpegArguments(p0);
        QVERIFY(a0.contains(QStringLiteral("libvorbis")));
        const int i = a0.indexOf(QStringLiteral("-q:a"));
        QVERIFY(i >= 0 && a0.value(i + 1) == QStringLiteral("10"));
        QVERIFY(Converter::profileSummary(QStringLiteral("ogg"), 0).contains(QStringLiteral("10")));
    }
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("opus"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("opus"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("opus"), 2);
        QCOMPARE(p0.bitrateKbps, 510);
        QCOMPARE(p1.bitrateKbps, 128);
        QCOMPARE(p2.bitrateKbps, 64);
        QCOMPARE(p0.sampleRate, 48000);
        const QStringList a0 = Converter::ffmpegArguments(p0);
        QVERIFY(a0.contains(QStringLiteral("libopus")));
        QVERIFY(a0.contains(QStringLiteral("510k")));
        QVERIFY(a0.contains(QStringLiteral("48000")));
        const QStringList a2 = Converter::ffmpegArguments(p2);
        QVERIFY(a2.contains(QStringLiteral("64k")));
    }
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("m4a"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("m4a"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("m4a"), 2);
        QCOMPARE(p0.bitrateKbps, 320);
        QCOMPARE(p1.bitrateKbps, 192);
        QCOMPARE(p2.bitrateKbps, 128);
        const QStringList a0 = Converter::ffmpegArguments(p0);
        QVERIFY(a0.contains(QStringLiteral("aac")));
        QVERIFY(a0.contains(QStringLiteral("320k")));
        QCOMPARE(Converter::muxerForTarget(QStringLiteral("m4a")), QStringLiteral("ipod"));
    }
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("flac"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("flac"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("flac"), 2);
        QCOMPARE(p0.flacLevel, 8);
        QCOMPARE(p1.flacLevel, 5);
        QCOMPARE(p2.flacLevel, 0);
        const QStringList a0 = Converter::ffmpegArguments(p0);
        QVERIFY(a0.contains(QStringLiteral("flac")));
        const int li = a0.indexOf(QStringLiteral("-compression_level"));
        QVERIFY(li >= 0 && a0.value(li + 1) == QStringLiteral("8"));
        QVERIFY(Converter::profileLabels(QStringLiteral("flac")).first().contains(QStringLiteral("nivel 8")));
        QVERIFY(!Converter::profileLabels(QStringLiteral("flac")).first().contains(QStringLiteral("Máxima calidad")));
        QVERIFY(Converter::profileSummary(QStringLiteral("flac"), 0).contains(QStringLiteral("sin pérdida")));
    }
    {
        const ConvertOptions p0 = Converter::profileOptions(QStringLiteral("wav"), 0);
        const ConvertOptions p1 = Converter::profileOptions(QStringLiteral("wav"), 1);
        const ConvertOptions p2 = Converter::profileOptions(QStringLiteral("wav"), 2);
        QCOMPARE(p0.wavBits, 24);
        QCOMPARE(p1.wavBits, 16);
        QCOMPARE(p2.wavBits, 16);
        QCOMPARE(p0.sampleRate, 0);
        QCOMPARE(p1.sampleRate, 0);
        QCOMPARE(p2.sampleRate, 44100);
        QVERIFY(Converter::ffmpegArguments(p0).contains(QStringLiteral("pcm_s24le")));
        QVERIFY(Converter::ffmpegArguments(p1).contains(QStringLiteral("pcm_s16le")));
        QVERIFY(Converter::ffmpegArguments(p2).contains(QStringLiteral("44100")));
        QVERIFY(!Converter::profileLabels(QStringLiteral("wav")).first().contains(QStringLiteral("Máxima calidad")));
    }

    // --- Opciones avanzadas ---
    {
        ConvertOptions o = Converter::profileOptions(QStringLiteral("mp3"), 0);
        o.advanced = true;
        o.vbr = true;
        o.vbrQuality = 3;
        o.sampleRate = 44100;
        o.channels = 1;
        const QStringList a = Converter::ffmpegArguments(o);
        QVERIFY(a.contains(QStringLiteral("-q:a")));
        const int qi = a.indexOf(QStringLiteral("-q:a"));
        QVERIFY(qi >= 0 && a.value(qi + 1) == QStringLiteral("3"));
        QVERIFY(!a.contains(QStringLiteral("-b:a")));
        QVERIFY(a.contains(QStringLiteral("-ar")) && a.contains(QStringLiteral("44100")));
        QVERIFY(a.contains(QStringLiteral("-ac")) && a.contains(QStringLiteral("1")));
        const QString sum = Converter::summary(o);
        QVERIFY2(sum.contains(QStringLiteral("VBR V3")) && sum.contains(QStringLiteral("44,1 kHz"))
                     && sum.contains(QStringLiteral("mono")), qPrintable(sum));
    }
    {
        ConvertOptions o = Converter::profileOptions(QStringLiteral("opus"), 1);
        o.sampleRate = 44100; // se ignora: Opus siempre a 48 kHz
        o.bitrateKbps = 96;
        const QStringList a = Converter::ffmpegArguments(o);
        QVERIFY(a.contains(QStringLiteral("96k")));
        QVERIFY(a.contains(QStringLiteral("48000")));
        QVERIFY(!a.contains(QStringLiteral("44100")));
    }

    // checkFfmpeg con ruta invalida.
    QString ver;
    QString err;
    QVERIFY(!Converter::checkFfmpeg(QStringLiteral("C:/no/existe/ffmpeg.exe"), &ver, &err));
    QVERIFY(!err.isEmpty());
}

namespace {

bool runProcess(const QString &program, const QStringList &args, QByteArray *stdOut = nullptr,
                QByteArray *stdErr = nullptr, int timeoutMs = 60000)
{
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForStarted(10000))
        return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        return false;
    }
    if (stdOut)
        *stdOut = proc.readAllStandardOutput();
    if (stdErr)
        *stdErr = proc.readAllStandardError();
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QJsonObject ffprobeStream(const QString &ffprobe, const QString &path)
{
    QByteArray out;
    QStringList args = { QStringLiteral("-v"), QStringLiteral("error"),
                         QStringLiteral("-select_streams"), QStringLiteral("a:0"),
                         QStringLiteral("-show_entries"),
                         QStringLiteral("stream=codec_name,bit_rate,sample_rate,channels,bits_per_sample,bits_per_raw_sample"),
                         QStringLiteral("-show_entries"), QStringLiteral("format=bit_rate,size"),
                         QStringLiteral("-of"), QStringLiteral("json"), path };
    if (!runProcess(ffprobe, args, &out))
        return {};
    const QJsonObject root = QJsonDocument::fromJson(out).object();
    QJsonObject merged = root.value(QStringLiteral("format")).toObject();
    const QJsonArray streams = root.value(QStringLiteral("streams")).toArray();
    if (!streams.isEmpty()) {
        const QJsonObject s = streams.first().toObject();
        for (auto it = s.begin(); it != s.end(); ++it)
            merged.insert(it.key(), it.value());
    }
    return merged;
}

} // namespace

void TestCore::convertReal()
{
    const QString ffmpeg = Converter::resolveFfmpeg();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible; se omite la prueba de conversión real");
    QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
#ifdef Q_OS_WIN
    if (ffprobe.isEmpty())
        ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe.exe"));
#endif
    if (ffprobe.isEmpty()) {
        const QFileInfo fi(ffmpeg);
        const QString candidate = fi.absolutePath() + QLatin1Char('/') + QStringLiteral("ffprobe")
#ifdef Q_OS_WIN
            + QStringLiteral(".exe")
#endif
            ;
        if (QFileInfo::exists(candidate))
            ffprobe = candidate;
    }
    if (ffprobe.isEmpty())
        QSKIP("ffprobe no está disponible; se omite la verificación de calidades");

    QString ver;
    QString err;
    QVERIFY2(Converter::checkFfmpeg(ffmpeg, &ver, &err), qPrintable(err));
    QVERIFY2(ver.contains(QStringLiteral("ffmpeg version")), qPrintable(ver));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString srcWav = dir.path() + "/source.wav";
    const QString srcMp3 = dir.path() + "/source.mp3";
    const QString outDir = dir.path() + "/out";

    // Ruido blanco estereo independiente (48 kHz, 24 bits, 3 s): llega de
    // verdad a los bitrates maximos de AAC/Vorbis/Opus.
    {
        QStringList args = { QStringLiteral("-y"), QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
            QStringLiteral("anoisesrc=d=3.0:c=white:r=48000:a=0.5:seed=1"),
            QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
            QStringLiteral("anoisesrc=d=3.0:c=white:r=48000:a=0.5:seed=42"),
            QStringLiteral("-filter_complex"),
            QStringLiteral("[0:a][1:a]join=inputs=2:channel_layout=stereo"),
            QStringLiteral("-c:a"), QStringLiteral("pcm_s24le"), srcWav };
        QByteArray e;
        QVERIFY2(runProcess(ffmpeg, args, nullptr, &e), e.constData());
    }
    {
        QStringList args = { QStringLiteral("-y"), QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-i"), srcWav, QStringLiteral("-c:a"), QStringLiteral("libmp3lame"),
            QStringLiteral("-b:a"), QStringLiteral("320k"), srcMp3 };
        QByteArray e;
        QVERIFY2(runProcess(ffmpeg, args, nullptr, &e), e.constData());
    }

    TrackFields target;
    target.title = QStringLiteral("夜に駆ける");
    target.artist = QStringLiteral("米津玄師");
    target.album = QStringLiteral("Álbum convertido");
    target.albumArtist = QStringLiteral("Artista Álbum");
    target.composer = QStringLiteral("Compositor");
    target.genre = QStringLiteral("J-Pop");
    target.comment = QStringLiteral("Comentario con ñ y 漢字");
    target.lyrics = QStringLiteral("La la la\nsegunda línea");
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

    const QByteArray srcWavBefore = readAll(srcWav);
    const QByteArray srcWavHash = sha(srcWavBefore);
    QByteArray wavPcm;
    QVERIFY(runProcess(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"),
                                 srcWav, QStringLiteral("-f"), QStringLiteral("s32le"), QStringLiteral("-") },
                       &wavPcm));
    QVERIFY(wavPcm.size() > 100000);
    const QByteArray wavPcmHash = sha(wavPcm);

    const auto convertOne = [&](const ConvertOptions &opts, const QString &src, const QString &dest,
                                ConvertReport *report) -> bool {
        ConvertItem item;
        item.sourcePath = src;
        item.destPath = dest;
        item.fields = target;
        ConversionWorker worker(ffmpeg, opts, { item });
        bool done = false;
        QObject::connect(&worker, &ConversionWorker::finished, &worker,
                         [&](const ConvertReport &r) { *report = r; done = true; });
        worker.run();
        return done && report->outcomes.size() == 1;
    };

    for (const QString &fmt : Converter::targetFormats()) {
        const QString ext = Converter::outputExtension(fmt);
        const QString src = (fmt == QLatin1String("wav")) ? srcMp3 : srcWav;
        const QByteArray srcBefore = readAll(src);
        const QByteArray srcHash = sha(srcBefore);
        QList<qint64> sizes;
        QList<double> streamBr;
        QList<double> fmtBr;
        QList<int> rates;
        for (int profile = 0; profile <= 2; ++profile) {
            const ConvertOptions opts = Converter::profileOptions(fmt, profile);
            const QString dest = QStringLiteral("%1/%2-p%3.%4").arg(outDir, fmt).arg(profile).arg(ext);
            ConvertReport report;
            const bool done = convertOne(opts, src, dest, &report);
            QVERIFY2(done, qPrintable(QStringLiteral("%1 p%2: el worker no terminó").arg(fmt).arg(profile)));
            const ConvertOutcome &oc = report.outcomes.first();
            QVERIFY2(oc.status == ConvertOutcome::Status::Ok,
                     qPrintable(QStringLiteral("%1 p%2: %3").arg(fmt).arg(profile).arg(oc.message)));
            QVERIFY(QFileInfo::exists(dest));
            QVERIFY(!QFileInfo::exists(dest + QStringLiteral(".part.") + ext));
            QCOMPARE(sha(readAll(src)), srcHash); // el original nunca cambia

            // Etiquetas, portada e IDs de MusicBrainz exactos.
            TrackFields got;
            QVERIFY2(TagIO::read(dest, ext, &got, &err), qPrintable(fmt + ": " + err));
            const QString diffs = describeDiffs(target, got);
            QVERIFY2(diffs.isEmpty(), qPrintable(QStringLiteral("%1 p%2: %3").arg(fmt).arg(profile).arg(diffs)));

            const QJsonObject info = ffprobeStream(ffprobe, dest);
            QVERIFY2(!info.isEmpty(), qPrintable(QStringLiteral("%1 p%2: ffprobe vacío").arg(fmt).arg(profile)));
            const QString codec = info.value(QStringLiteral("codec_name")).toString();
            const double sbr = info.value(QStringLiteral("bit_rate")).toString().toDouble();
            const double fbr = info.value(QStringLiteral("format_bit_rate")).toString().toDouble();
            // format_bit_rate no existe: el objeto format trae bit_rate que se
            // fusiona; lo releemos por separado para no confundirlo con stream.
            QByteArray probeOut;
            QVERIFY(runProcess(ffprobe, { QStringLiteral("-v"), QStringLiteral("error"),
                                          QStringLiteral("-show_entries"), QStringLiteral("format=bit_rate,size"),
                                          QStringLiteral("-of"), QStringLiteral("json"), dest }, &probeOut));
            const QJsonObject fmtObj = QJsonDocument::fromJson(probeOut).object()
                                           .value(QStringLiteral("format")).toObject();
            const double formatBr = fmtObj.value(QStringLiteral("bit_rate")).toString().toDouble();
            const qint64 size = static_cast<qint64>(fmtObj.value(QStringLiteral("size")).toString().toLongLong());
            const int rate = info.value(QStringLiteral("sample_rate")).toString().toInt();
            Q_UNUSED(fbr);
            sizes << size;
            fmtBr << formatBr;
            rates << rate;

            const QString where = QStringLiteral("%1 p%2 (%3, %4 bps, %5 Hz)")
                                      .arg(fmt).arg(profile).arg(codec).arg(formatBr).arg(rate);
            if (fmt == QLatin1String("mp3")) {
                QCOMPARE(codec, QStringLiteral("mp3"));
                QByteArray so;
                QVERIFY(runProcess(ffprobe, { QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-select_streams"), QStringLiteral("a:0"),
                    QStringLiteral("-show_entries"), QStringLiteral("stream=bit_rate"),
                    QStringLiteral("-of"), QStringLiteral("default=nw=1:nk=1"), dest }, &so));
                const double br = so.trimmed().toDouble();
                const double want = profile == 0 ? 320000.0 : (profile == 1 ? 192000.0 : 128000.0);
                QVERIFY2(qAbs(br - want) / want < 0.03,
                         qPrintable(QStringLiteral("%1: bitrate %2, esperado %3").arg(where).arg(br).arg(want)));
                QCOMPARE(rate, 48000);
            } else if (fmt == QLatin1String("m4a")) {
                QCOMPARE(codec, QStringLiteral("aac"));
                const double want = profile == 0 ? 320000.0 : (profile == 1 ? 192000.0 : 128000.0);
                // Se mide solo la pista de audio: en 3 s, las etiquetas y la portada
                // inflan varios puntos el bitrate del contenedor.
                QVERIFY2(qAbs(sbr - want) / want < 0.08,
                         qPrintable(QStringLiteral("%1: bitrate de audio %2, esperado %3").arg(where).arg(sbr).arg(want)));
                QCOMPARE(rate, 48000);
            } else if (fmt == QLatin1String("ogg")) {
                QCOMPARE(codec, QStringLiteral("vorbis"));
                QCOMPARE(rate, 48000);
            } else if (fmt == QLatin1String("opus")) {
                QCOMPARE(codec, QStringLiteral("opus"));
                QCOMPARE(rate, 48000);
                const double want = profile == 0 ? 510000.0 : (profile == 1 ? 128000.0 : 64000.0);
                QVERIFY2(qAbs(formatBr - want) / want < 0.15,
                         qPrintable(QStringLiteral("%1: bitrate %2, esperado ~%3").arg(where).arg(formatBr).arg(want)));
            } else if (fmt == QLatin1String("flac")) {
                QCOMPARE(codec, QStringLiteral("flac"));
                // Sin perdida real: el PCM decodificado coincide bit a bit con el original.
                QByteArray pcm;
                QVERIFY(runProcess(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"),
                                             dest, QStringLiteral("-f"), QStringLiteral("s32le"),
                                             QStringLiteral("-") }, &pcm));
                QVERIFY2(sha(pcm) == wavPcmHash,
                         qPrintable(QStringLiteral("%1: el PCM decodificado difiere del original").arg(where)));
            } else if (fmt == QLatin1String("wav")) {
                QCOMPARE(codec, profile == 0 ? QStringLiteral("pcm_s24le") : QStringLiteral("pcm_s16le"));
                const int bits = info.contains(QStringLiteral("bits_per_sample"))
                                     ? info.value(QStringLiteral("bits_per_sample")).toInt()
                                     : info.value(QStringLiteral("bits_per_raw_sample")).toInt();
                QCOMPARE(bits, profile == 0 ? 24 : 16);
                QCOMPARE(rate, profile == 2 ? 44100 : 48000);
            }
        }

        if (fmt == QLatin1String("ogg")) {
            QVERIFY2(sizes.at(0) > sizes.at(1) && sizes.at(1) > sizes.at(2),
                     qPrintable(QStringLiteral("ogg: tamanos %1 %2 %3").arg(sizes.at(0)).arg(sizes.at(1)).arg(sizes.at(2))));
            QVERIFY2(fmtBr.at(0) > 400000.0,
                     qPrintable(QStringLiteral("ogg q10: bitrate %1").arg(fmtBr.at(0))));
        } else if (fmt == QLatin1String("flac")) {
            // Los tres niveles son sin perdida (comprobado bit a bit arriba).
            // Los niveles de mayor compresion no superan al mas rapido (nivel 0);
            // entre 8 y 5 el tamano puede variar ligeramente segun el contenido.
            QVERIFY2(sizes.at(0) <= sizes.at(2) && sizes.at(1) <= sizes.at(2),
                     qPrintable(QStringLiteral("flac: tamanos %1 %2 %3").arg(sizes.at(0)).arg(sizes.at(1)).arg(sizes.at(2))));
        }
    }

    // Conversion con portada diferida: la portada se lee del archivo fuente.
    {
        const QString srcCover = dir.path() + "/source_cover.wav";
        QVERIFY(QFile::copy(srcWav, srcCover));
        TrackFields sf;
        QString err2;
        QVERIFY(TagIO::read(srcCover, QStringLiteral("wav"), &sf, &err2));
        sf.cover = tinyPng();
        sf.coverMime = QStringLiteral("image/png");
        QVERIFY2(TagIO::write(srcCover, QStringLiteral("wav"), sf, &err2), qPrintable(err2));

        TrackFields lazyFields = sf;
        lazyFields.cover.clear();
        lazyFields.coverMime.clear();
        ConvertItem item;
        item.sourcePath = srcCover;
        item.destPath = dir.path() + "/out/cover_lazy.flac";
        item.fields = lazyFields;
        item.coverFromSource = true;
        ConvertReport report;
        {
            ConversionWorker worker(ffmpeg, Converter::profileOptions(QStringLiteral("flac"), 1), { item });
            QObject::connect(&worker, &ConversionWorker::finished, &worker,
                             [&](const ConvertReport &r) { report = r; });
            worker.run();
        }
        QCOMPARE(report.outcomes.size(), 1);
        QVERIFY2(report.outcomes.first().status == ConvertOutcome::Status::Ok,
                 qPrintable(report.outcomes.first().message));
        TrackFields got;
        QVERIFY2(TagIO::read(item.destPath, QStringLiteral("flac"), &got, &err2), qPrintable(err2));
        QCOMPARE(got.cover, tinyPng());
        QCOMPARE(got.coverMime, QStringLiteral("image/png"));
    }

    QCOMPARE(sha(readAll(srcWav)), srcWavHash);
    QVERIFY(dir.isValid());
}

void TestCore::convertErrors()
{
    const QString ffmpeg = Converter::resolveFfmpeg();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible; se omite la prueba de errores de conversión");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = dir.path() + "/src.mp3";
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/yoru_ni_kakeru.mp3"), src));
    const QByteArray before = readAll(src);
    const ConvertOptions opts = Converter::profileOptions(QStringLiteral("flac"), 0);

    const auto run = [&](const QString &ff, const QList<ConvertItem> &items) {
        ConversionWorker worker(ff, opts, items);
        ConvertReport report;
        QObject::connect(&worker, &ConversionWorker::finished, &worker,
                         [&](const ConvertReport &r) { report = r; });
        worker.run();
        return report;
    };

    // Destino vacio (omitido por colision) y origen inexistente.
    {
        ConvertItem skipped;
        skipped.sourcePath = src;
        skipped.destPath.clear();
        ConvertItem missing;
        missing.sourcePath = dir.path() + "/no existe.mp3";
        missing.destPath = dir.path() + "/out.flac";
        const ConvertReport r = run(ffmpeg, { skipped, missing });
        QCOMPARE(r.outcomes.size(), 2);
        QCOMPARE(r.outcomes.at(0).status, ConvertOutcome::Status::Skipped);
        QCOMPARE(r.outcomes.at(1).status, ConvertOutcome::Status::Failed);
        QVERIFY(r.outcomes.at(1).message.contains(QStringLiteral("ya no existe")));
        QVERIFY(!QFileInfo::exists(missing.destPath));
    }

    // Mismo destino que el original: se rechaza sin tocar el archivo.
    {
        ConvertItem same;
        same.sourcePath = src;
        same.destPath = src;
        const ConvertReport r = run(ffmpeg, { same });
        QCOMPARE(r.outcomes.size(), 1);
        QCOMPARE(r.outcomes.first().status, ConvertOutcome::Status::Failed);
        QVERIFY(r.outcomes.first().message.contains(QStringLiteral("original")));
        QCOMPARE(readAll(src), before);
    }

    // FFmpeg inexistente: error controlado y sin restos.
    {
        ConvertItem item;
        item.sourcePath = src;
        item.destPath = dir.path() + "/fallo.flac";
        ConvertReport r;
        {
            ConversionWorker worker(QStringLiteral("C:/no/existe/ffmpeg.exe"), opts, { item });
            QObject::connect(&worker, &ConversionWorker::finished, &worker,
                             [&](const ConvertReport &rep) { r = rep; });
            worker.run();
        }
        QCOMPARE(r.outcomes.size(), 1);
        QCOMPARE(r.outcomes.first().status, ConvertOutcome::Status::Failed);
        QVERIFY(!r.outcomes.first().message.isEmpty());
        QVERIFY(!QFileInfo::exists(item.destPath));
        QVERIFY(!QFileInfo::exists(item.destPath + QStringLiteral(".part.flac")));
        QCOMPARE(readAll(src), before);
    }

    // Un MP3 corrupto como origen: FFmpeg falla y se informa del error.
    {
        const QString corrupt = dir.path() + "/corrupto.mp3";
        {
            QFile f(corrupt);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("esto no es audio");
        }
        ConvertItem item;
        item.sourcePath = corrupt;
        item.destPath = dir.path() + "/corrupto.flac";
        const ConvertReport r = run(ffmpeg, { item });
        QCOMPARE(r.outcomes.size(), 1);
        QCOMPARE(r.outcomes.first().status, ConvertOutcome::Status::Failed);
        QVERIFY(!r.outcomes.first().message.isEmpty());
        QVERIFY(!QFileInfo::exists(item.destPath));
        QVERIFY(!QFileInfo::exists(item.destPath + QStringLiteral(".part.flac")));
        QCOMPARE(readAll(corrupt), QByteArray("esto no es audio"));
    }

    // Informe legible.
    const QString text = Converter::reportText(ConvertReport{ { ConvertOutcome{ ConvertOutcome::Status::Ok, src, dir.path() + "/x.flac", QStringLiteral("Convertido.") } }, false, 0 });
    QVERIFY(text.contains(QStringLiteral("convertidos: 1")));
    QVERIFY(text.contains(QStringLiteral("[OK]")));
    QVERIFY(text.contains(QStringLiteral("originales no se han modificado")));
}

void TestCore::lazyCoversAndCache()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = dir.path() + "/con_portada.flac";
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/Lemon.flac"), src));

    TrackFields full;
    QString err;
    QVERIFY2(TagIO::read(src, QStringLiteral("flac"), &full, &err), qPrintable(err));
    full.cover = tinyPng();
    full.coverMime = QStringLiteral("image/png");
    QVERIFY2(TagIO::write(src, QStringLiteral("flac"), full, &err), qPrintable(err));

    // Lectura sin portada: metadatos y duracion si, bytes de imagen no.
    TrackFields meta;
    int durationMs = 0;
    QVERIFY2(TagIO::read(src, QStringLiteral("flac"), &meta, &err, &durationMs, false), qPrintable(err));
    QCOMPARE(meta.title, full.title);
    QCOMPARE(meta.artist, full.artist);
    QVERIFY(meta.cover.isEmpty());
    QVERIFY(meta.coverMime.isEmpty());
    QVERIFY(durationMs > 0);

    // Lectura bajo demanda de la portada.
    QByteArray cover;
    QString mime;
    QVERIFY2(TagIO::readCover(src, QStringLiteral("flac"), &cover, &mime, &err), qPrintable(err));
    QCOMPARE(cover, tinyPng());
    QCOMPARE(mime, QStringLiteral("image/png"));
    QByteArray noCover;
    QString noMime;
    QVERIFY(TagIO::readCover(QStringLiteral(MM_TEST_DATA_DIR "/audio/Lemon.flac"),
                             QStringLiteral("flac"), &noCover, &noMime, &err));
    QVERIFY(noCover.isEmpty());
    QVERIFY(!TagIO::readCover(dir.path() + "/no existe.flac", QStringLiteral("flac"), &cover, &mime, &err));

    // Cache derivado de Track: mascara de japonés y modificado con portada diferida.
    TrackFields plain = meta;
    plain.title = QStringLiteral("Lemon");
    plain.artist = QStringLiteral("Kenshi Yonezu");
    plain.album = QStringLiteral("STRAY SHEEP");
    plain.albumArtist.clear();
    plain.composer.clear();
    plain.genre.clear();
    plain.comment.clear();
    plain.lyrics.clear();

    Track t;
    t.filePath = src;
    t.suffix = QStringLiteral("flac");
    t.original = plain;
    t.current = plain;
    t.current.title = QStringLiteral("夜に駆ける");
    t.current.artist = QStringLiteral("米津玄師");
    QVERIFY(t.isModified());
    QVERIFY(t.hasJapaneseInConvertible());
    QCOMPARE(t.jpMask(), quint8((1u << 0) | (1u << 1))); // Title + Artist
    t.current = plain;
    t.invalidateCache();
    QVERIFY(!t.isModified());
    QVERIFY(!t.hasJapaneseInConvertible());
    QCOMPARE(t.jpMask(), quint8(0));

    t.current.cover = tinyPng();
    t.current.coverMime = QStringLiteral("image/png");
    t.coverStored = true;
    t.coverDirty = true;
    t.invalidateCache();
    QVERIFY(t.isModified());
    t.coverDirty = false;
    t.invalidateCache();
    QVERIFY(!t.isModified());

    // Etiquetas de cambios con portada diferida.
    TrackFields a = meta;
    TrackFields b = meta;
    b.title = QStringLiteral("Nuevo");
    b.cover = tinyPng();
    b.coverMime = QStringLiteral("image/png");
    QVERIFY(changedFieldLabels(a, b).contains(QStringLiteral("Portada")));
    const QStringList lazyLabels = changedFieldLabels(a, b, true, false);
    QVERIFY(lazyLabels.contains(QStringLiteral("Título")));
    QVERIFY(!lazyLabels.contains(QStringLiteral("Portada")));
    QVERIFY(changedFieldLabels(a, b, true, true).contains(QStringLiteral("Portada")));

    // Exportacion con portada leida del origen (solo en el hilo de trabajo).
    ExportItem item;
    item.sourcePath = src;
    item.suffix = QStringLiteral("flac");
    item.destPath = dir.path() + "/exportada.flac";
    item.original = meta;
    item.fields = meta;
    item.fields.title = QStringLiteral("Nuevo");
    item.coverFromSource = true;
    item.coverChanged = false;
    ExportOutcome out;
    QVERIFY2(Export::exportOne(item, &out), qPrintable(out.message));
    TrackFields got;
    QVERIFY(TagIO::read(item.destPath, QStringLiteral("flac"), &got, &err));
    QCOMPARE(got.cover, tinyPng());
    QCOMPARE(got.coverMime, QStringLiteral("image/png"));
    QCOMPARE(got.title, QStringLiteral("Nuevo"));
    QVERIFY(out.changedFields.contains(QStringLiteral("Título")));
    QVERIFY(!out.changedFields.contains(QStringLiteral("Portada")));

    // Exportacion con portada eliminada/modificada almacenada en la pista.
    ExportItem removed = item;
    removed.destPath = dir.path() + "/sin_portada.flac";
    removed.fields.cover.clear();
    removed.fields.coverMime.clear();
    removed.coverFromSource = false;
    removed.coverChanged = true;
    ExportOutcome outRemoved;
    QVERIFY2(Export::exportOne(removed, &outRemoved), qPrintable(outRemoved.message));
    TrackFields gotRemoved;
    QVERIFY(TagIO::read(removed.destPath, QStringLiteral("flac"), &gotRemoved, &err));
    QVERIFY(gotRemoved.cover.isEmpty());
    QVERIFY(outRemoved.changedFields.contains(QStringLiteral("Portada")));
    Q_UNUSED(full);
}

namespace {

TrackFields sampleFields(const QString &title, const QString &artist)
{
    TrackFields f;
    f.title = title;
    f.artist = artist;
    f.album = QStringLiteral("Álbum ñ 漢字");
    f.albumArtist = QStringLiteral("Artista del álbum");
    f.composer = QStringLiteral("Compositor");
    f.genre = QStringLiteral("J-Pop");
    f.comment = QStringLiteral("Comentario con \"comillas\" y\nsalto de línea");
    f.lyrics = QStringLiteral("La la la\nsegunda línea");
    f.year = 2020;
    f.track = 4;
    f.trackTotal = 15;
    f.disc = 1;
    f.discTotal = 2;
    f.mbRecordingId = QStringLiteral("8aa1b14d-3913-4e9c-a437-3038a3f76de2");
    f.mbReleaseTrackId = QStringLiteral("7d562ac5-f241-41a5-a3df-b18b72782ff5");
    f.mbReleaseId = QStringLiteral("df0ebd2a-e7c5-4899-bdd0-c3a7ac437ec0");
    f.mbArtistId = QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046");
    f.mbAlbumArtistId = QStringLiteral("09d4a85c-4916-4b4e-bc96-c4cfcf371046");
    f.mbReleaseGroupId = QStringLiteral("7bf1777c-48b4-491d-aaea-1405c8dd8845");
    return f;
}

} // namespace

void TestCore::projectFileRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString p1 = dir.path() + "/uno.flac";
    const QString p2 = dir.path() + "/dos.mp3";
    const QString p3 = dir.path() + "/no_existe_tres.opus";
    for (const QString &p : { p1, p2 }) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }

    QList<Track> tracks;

    // 1) Portada diferida (sin bytes en el proyecto), conversion pendiente.
    Track t1;
    t1.filePath = p1;
    t1.rootDir = dir.path();
    t1.suffix = QStringLiteral("flac");
    t1.durationMs = 123456;
    t1.original = sampleFields(QStringLiteral("夜に駆ける"), QStringLiteral("米津玄師"));
    t1.current = t1.original;
    t1.current.title = QStringLiteral("Yoru ni Kakeru");
    t1.current.comment = QStringLiteral("Comentario con \"comillas\" y\nsalto de línea");
    t1.converted = true;
    t1.savedOnce = true;
    t1.warnings << QStringLiteral("Título: «龘»") << QStringLiteral("Aviso con, coma y \"comillas\"");
    t1.preConvert.insert(static_cast<int>(Field::Title), QStringLiteral("夜に駆ける"));
    t1.preConvert.insert(static_cast<int>(Field::Comment), QStringLiteral("Comentario con \"comillas\" y\nsalto de línea"));
    tracks << t1;

    // 2) Portada modificada almacenada + MusicBrainz con instantanea previa.
    Track t2;
    t2.filePath = p2;
    t2.rootDir = dir.path();
    t2.suffix = QStringLiteral("mp3");
    t2.durationMs = 295000;
    t2.original = sampleFields(QStringLiteral("Original"), QStringLiteral("Artista"));
    t2.current = sampleFields(QStringLiteral("Título nuevo"), QStringLiteral("Artista nuevo"));
    t2.current.cover = tinyPng();
    t2.current.coverMime = QStringLiteral("image/png");
    t2.coverStored = true;
    t2.coverDirty = true;
    t2.hasPreMb = true;
    t2.preMbFields = t2.original;
    t2.preMbCoverStored = false;
    t2.preMbCoverDirty = false;
    tracks << t2;

    // 3) Portada eliminada (stored vacia) y pre-MB con portada almacenada.
    Track t3;
    t3.filePath = p3; // no existe: debe informarse en missingFiles
    t3.rootDir = QString();
    t3.suffix = QStringLiteral("opus");
    t3.durationMs = 1000;
    t3.original = sampleFields(QStringLiteral("Base"), QStringLiteral("Artista base"));
    t3.current = t3.original;
    t3.coverStored = true;
    t3.coverDirty = true;
    t3.hasPreMb = true;
    t3.preMbFields = t3.original;
    t3.preMbFields.cover = tinyPng();
    t3.preMbFields.coverMime = QStringLiteral("image/png");
    t3.preMbCoverStored = true;
    t3.preMbCoverDirty = true;
    tracks << t3;

    const QString proj = dir.path() + "/sub/prueba.mmproj";
    QString err;
    QVERIFY2(ProjectFile::save(proj, tracks, 1, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(proj));
    QVERIFY(QFileInfo(proj).size() > 0);
    // El proyecto no debe duplicar la portada diferida de t1 (solo guarda
    // portadas almacenadas): su tamano es pequeno.
    QVERIFY2(QFileInfo(proj).size() < 200 * 1024, qPrintable(QString::number(QFileInfo(proj).size())));

    QList<Track> loaded;
    int selectedRow = -99;
    QStringList missing;
    QVERIFY2(ProjectFile::load(proj, &loaded, &selectedRow, &missing, &err), qPrintable(err));
    QCOMPARE(selectedRow, 1);
    QCOMPARE(loaded.size(), 3);
    QCOMPARE(missing, QStringList{ p3 });

    for (int i = 0; i < tracks.size(); ++i) {
        const Track &w = tracks.at(i);
        const Track &g = loaded.at(i);
        QCOMPARE(g.filePath, w.filePath);
        QCOMPARE(g.rootDir, w.rootDir);
        QCOMPARE(g.suffix, w.suffix);
        QCOMPARE(g.durationMs, w.durationMs);
        QVERIFY2(g.original == w.original, qPrintable(QStringLiteral("original pista %1").arg(i)));
        QVERIFY2(g.current == w.current, qPrintable(QStringLiteral("current pista %1").arg(i)));
        QCOMPARE(g.coverStored, w.coverStored);
        QCOMPARE(g.coverDirty, w.coverDirty);
        QCOMPARE(g.converted, w.converted);
        QCOMPARE(g.savedOnce, w.savedOnce);
        QCOMPARE(g.warnings, w.warnings);
        QVERIFY(g.preConvert == w.preConvert);
        QCOMPARE(g.hasPreMb, w.hasPreMb);
        QVERIFY2(g.preMbFields == w.preMbFields, qPrintable(QStringLiteral("preMbFields pista %1").arg(i)));
        QCOMPARE(g.preMbCoverStored, w.preMbCoverStored);
        QCOMPARE(g.preMbCoverDirty, w.preMbCoverDirty);
        g.invalidateCache();
        QCOMPARE(g.isModified(), w.isModified());
    }

    // Proyecto vacio valido.
    const QString emptyProj = dir.path() + "/vacio.mmproj";
    QVERIFY2(ProjectFile::save(emptyProj, QList<Track>(), -1, &err), qPrintable(err));
    QList<Track> emptyLoaded;
    int emptyRow = 5;
    QVERIFY2(ProjectFile::load(emptyProj, &emptyLoaded, &emptyRow, nullptr, &err), qPrintable(err));
    QVERIFY(emptyLoaded.isEmpty());
    QCOMPARE(emptyRow, -1);
}

void TestCore::projectFileErrors()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString proj = dir.path() + "/valido.mmproj";
    Track t;
    t.filePath = dir.path() + "/a.mp3";
    t.suffix = QStringLiteral("mp3");
    t.original = sampleFields(QStringLiteral("A"), QStringLiteral("B"));
    t.current = t.original;
    QString err;
    QVERIFY2(ProjectFile::save(proj, { t }, 0, &err), qPrintable(err));
    const QByteArray valid = readAll(proj);
    QVERIFY(valid.size() > 16);

    const QList<Track> protectedList = { t };
    QList<Track> dest = protectedList;

    // No existe.
    QVERIFY(!ProjectFile::load(dir.path() + "/no existe.mmproj", &dest, nullptr, nullptr, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(dest.size(), protectedList.size());

    // Archivo que no es un proyecto (magia incorrecta).
    const QString garbage = dir.path() + "/basura.mmproj";
    {
        QFile f(garbage);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("esto no es un proyecto");
    }
    dest = protectedList;
    QVERIFY(!ProjectFile::load(garbage, &dest, nullptr, nullptr, &err));
    QVERIFY(err.contains(QStringLiteral("proyecto")) || err.contains(QStringLiteral("dañado")));
    QCOMPARE(dest.size(), protectedList.size());

    // Version futura no soportada.
    const QString future = dir.path() + "/futuro.mmproj";
    {
        QByteArray bytes = valid;
        QVERIFY(bytes.size() > 8);
        bytes[4] = 0; bytes[5] = 0; bytes[6] = 0; bytes[7] = 99; // version big-endian = 99
        QFile f(future);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    }
    dest = protectedList;
    QVERIFY(!ProjectFile::load(future, &dest, nullptr, nullptr, &err));
    QVERIFY2(err.contains(QStringLiteral("Versión")), qPrintable(err));
    QCOMPARE(dest.size(), protectedList.size());

    // Truncado.
    const QString truncated = dir.path() + "/truncado.mmproj";
    {
        QFile f(truncated);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(valid.left(valid.size() / 2));
    }
    dest = protectedList;
    QVERIFY(!ProjectFile::load(truncated, &dest, nullptr, nullptr, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(dest.size(), protectedList.size());

    // Un byte cambiado en la magia.
    const QString badMagic = dir.path() + "/mala_magia.mmproj";
    {
        QByteArray bytes = valid;
        bytes[0] = 'X';
        QFile f(badMagic);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    }
    dest = protectedList;
    QVERIFY(!ProjectFile::load(badMagic, &dest, nullptr, nullptr, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(dest.size(), protectedList.size());
}

// Guardar un cambio de titulo no debe perder nada de lo que la app no edita.
void TestCore::writePreservesUntouchedTags()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto wide = [](const QString &p) { return QFile::encodeName(p); };
    QString err;
    TrackFields f;

    const QString mp3 = dir.path() + "/a.mp3";
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/hanani.mp3"), mp3));
    QVERIFY(QFile::setPermissions(mp3, QFile::ReadOwner | QFile::WriteOwner));
    {
        TagLib::MPEG::File file(wide(mp3).constData());
        auto *t = file.ID3v2Tag(true);
        t->removeFrames("COMM");
        t->removeFrames("APIC");
        t->removeFrames("TDRC");
        auto *technical = new TagLib::ID3v2::CommentsFrame(TagLib::String::UTF8);
        technical->setDescription("iTunNORM");
        technical->setText("00000A");
        t->addFrame(technical);
        auto *comment = new TagLib::ID3v2::CommentsFrame(TagLib::String::UTF8);
        comment->setText("comentario real");
        t->addFrame(comment);
        for (auto type : { TagLib::ID3v2::AttachedPictureFrame::FrontCover,
                           TagLib::ID3v2::AttachedPictureFrame::BackCover }) {
            auto *p = new TagLib::ID3v2::AttachedPictureFrame;
            p->setType(type);
            p->setMimeType("image/jpeg");
            p->setPicture(TagLib::ByteVector("\xFF\xD8\xFF\xE0", 4));
            t->addFrame(p);
        }
        auto *date = new TagLib::ID3v2::TextIdentificationFrame("TDRC", TagLib::String::UTF8);
        date->setText("2020-05-17");
        t->addFrame(date);
        auto *artists = new TagLib::ID3v2::TextIdentificationFrame("TPE1", TagLib::String::UTF8);
        artists->setText(TagLib::StringList({ "Uno", "Dos" }));
        t->removeFrames("TPE1");
        t->addFrame(artists);
        file.ID3v1Tag(true)->setTitle("viejo");
        QVERIFY(file.save(TagLib::MPEG::File::AllTags, TagLib::File::StripNone, TagLib::ID3v2::v4));
    }
    QVERIFY2(TagIO::read(mp3, "mp3", &f, &err), qPrintable(err));
    QCOMPARE(f.comment, QStringLiteral("comentario real"));
    f.title = QStringLiteral("nuevo");
    QVERIFY2(TagIO::write(mp3, "mp3", f, &err), qPrintable(err));
    {
        TagLib::MPEG::File file(wide(mp3).constData());
        auto *t = file.ID3v2Tag();
        QCOMPARE(int(t->frameList("COMM").size()), 2);
        QCOMPARE(int(t->frameList("APIC").size()), 2);
        QCOMPARE(int(t->header()->majorVersion()), 4);
        QCOMPARE(QString::fromUtf8(t->frameList("TDRC").front()->toString().toCString(true)),
                 QStringLiteral("2020-05-17"));
        auto *artists = dynamic_cast<TagLib::ID3v2::TextIdentificationFrame *>(t->frameList("TPE1").front());
        QVERIFY(artists);
        QCOMPARE(int(artists->fieldList().size()), 2);
        QVERIFY(file.hasID3v1Tag());
        QCOMPARE(QString::fromLatin1(file.ID3v1Tag()->title().toCString()), QStringLiteral("nuevo"));
    }
    // Quitar el comentario conserva los datos tecnicos; cambiar el anio persiste.
    f.comment.clear();
    f.year = 1999;
    QVERIFY2(TagIO::write(mp3, "mp3", f, &err), qPrintable(err));
    TrackFields back;
    QVERIFY2(TagIO::read(mp3, "mp3", &back, &err), qPrintable(err));
    QCOMPARE(back.year, 1999);
    QVERIFY2(back.comment.isEmpty(), qPrintable(back.comment));
    {
        TagLib::MPEG::File file(wide(mp3).constData());
        QCOMPARE(int(file.ID3v2Tag()->frameList("COMM").size()), 1);
    }

    const QString flac = dir.path() + "/a.flac";
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/Lemon.flac"), flac));
    QVERIFY(QFile::setPermissions(flac, QFile::ReadOwner | QFile::WriteOwner));
    {
        TagLib::FLAC::File file(wide(flac).constData());
        auto *x = file.xiphComment(true);
        x->addField("ARTIST", "Uno", true);
        x->addField("ARTIST", "Dos", false);
        file.removePictures();
        for (auto type : { TagLib::FLAC::Picture::FrontCover, TagLib::FLAC::Picture::BackCover }) {
            auto *p = new TagLib::FLAC::Picture;
            p->setType(type);
            p->setMimeType("image/jpeg");
            p->setData(TagLib::ByteVector("\xFF\xD8\xFF\xE0", 4));
            file.addPicture(p);
        }
        QVERIFY(file.save());
    }
    QVERIFY2(TagIO::read(flac, "flac", &f, &err), qPrintable(err));
    f.title = QStringLiteral("nuevo");
    QVERIFY2(TagIO::write(flac, "flac", f, &err), qPrintable(err));
    f.cover = QByteArray("\xFF\xD8\xFF\xE1", 4); // nueva portada: la trasera sigue
    QVERIFY2(TagIO::write(flac, "flac", f, &err), qPrintable(err));
    QVERIFY2(TagIO::read(flac, "flac", &back, &err), qPrintable(err));
    QCOMPARE(back.cover, f.cover);
    {
        TagLib::FLAC::File file(wide(flac).constData());
        QCOMPARE(int(file.xiphComment()->fieldListMap()["ARTIST"].size()), 2);
        QCOMPARE(int(file.pictureList().size()), 2);
    }
}

// Lo mismo en M4A, WAV, Ogg y Opus: varios artistas, un campo ajeno y una
// segunda imagen sobreviven a cambiar el titulo y la portada.
void TestCore::writePreservesOtherFormats_data()
{
    QTest::addColumn<QString>("ext");
    for (const char *ext : { "m4a", "wav", "ogg", "opus" })
        QTest::newRow(ext) << QString::fromLatin1(ext);
}

void TestCore::writePreservesOtherFormats()
{
    QFETCH(QString, ext);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + "/a." + ext;
    if (ext == "ogg") { // no hay muestra Ogg en el repositorio
        const QString ffmpeg = Converter::resolveFfmpeg();
        if (ffmpeg.isEmpty())
            QSKIP("ffmpeg no está disponible");
        QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-f", "lavfi", "-i", "sine=duration=1",
                                             "-c:a", "libvorbis", path }), 0);
    } else {
        const QString sample = ext == "m4a" ? "hakujitsu.m4a" : ext == "wav" ? "test.wav" : "hanani.opus";
        QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/") + sample, path));
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
    }
    const QByteArray encoded = QFile::encodeName(path);
    const TagLib::ByteVector front("\xFF\xD8\xFF\xE0", 4), back("\xFF\xD8\xFF\xE2", 4);
    const auto picture = [](TagLib::FLAC::Picture::Type type, const TagLib::ByteVector &data) {
        auto *p = new TagLib::FLAC::Picture;
        p->setType(type);
        p->setMimeType("image/jpeg");
        p->setData(data);
        return p;
    };
    const auto addXiph = [&](TagLib::Ogg::XiphComment *x) {
        x->addField("ARTIST", "Uno", true);
        x->addField("ARTIST", "Dos", false);
        x->addField("CUSTOM", "ajeno", true);
        x->removeAllPictures();
        x->addPicture(picture(TagLib::FLAC::Picture::FrontCover, front));
        x->addPicture(picture(TagLib::FLAC::Picture::BackCover, back));
    };

    if (ext == "m4a") {
        TagLib::MP4::File file(encoded.constData());
        auto *t = file.tag();
        t->setItem("\251ART", TagLib::MP4::Item(TagLib::StringList({ "Uno", "Dos" })));
        t->setItem("----:com.apple.iTunes:CUSTOM", TagLib::MP4::Item(TagLib::StringList("ajeno")));
        TagLib::MP4::CoverArtList covers;
        covers.append(TagLib::MP4::CoverArt(TagLib::MP4::CoverArt::JPEG, front));
        covers.append(TagLib::MP4::CoverArt(TagLib::MP4::CoverArt::JPEG, back));
        t->setItem("covr", TagLib::MP4::Item(covers));
        QVERIFY(file.save());
    } else if (ext == "wav") {
        TagLib::RIFF::WAV::File file(encoded.constData());
        auto *t = file.ID3v2Tag();
        t->removeFrames("APIC");
        for (auto type : { TagLib::ID3v2::AttachedPictureFrame::FrontCover,
                           TagLib::ID3v2::AttachedPictureFrame::BackCover }) {
            auto *p = new TagLib::ID3v2::AttachedPictureFrame;
            p->setType(type);
            p->setMimeType("image/jpeg");
            p->setPicture(type == TagLib::ID3v2::AttachedPictureFrame::FrontCover ? front : back);
            t->addFrame(p);
        }
        auto *custom = new TagLib::ID3v2::CommentsFrame(TagLib::String::UTF8);
        custom->setDescription("iTunNORM");
        custom->setText("ajeno");
        t->addFrame(custom);
        file.InfoTag()->setTitle("viejo");
        QVERIFY(file.save());
    } else if (ext == "ogg") {
        TagLib::Ogg::Vorbis::File file(encoded.constData());
        addXiph(file.tag());
        QVERIFY(file.save());
    } else {
        TagLib::Ogg::Opus::File file(encoded.constData());
        addXiph(file.tag());
        QVERIFY(file.save());
    }

    QString err;
    TrackFields f;
    QVERIFY2(TagIO::read(path, ext, &f, &err), qPrintable(err));
    f.title = QStringLiteral("nuevo");
    f.cover = QByteArray("\xFF\xD8\xFF\xE1", 4);
    f.coverMime = QStringLiteral("image/jpeg");
    QVERIFY2(TagIO::write(path, ext, f, &err), qPrintable(err));
    TrackFields now;
    QVERIFY2(TagIO::read(path, ext, &now, &err), qPrintable(err));
    QCOMPARE(now.title, f.title);
    QCOMPARE(now.cover, f.cover);

    const auto checkXiph = [](TagLib::Ogg::XiphComment *x) {
        QCOMPARE(int(x->fieldListMap()["ARTIST"].size()), 2);
        QCOMPARE(int(x->fieldListMap()["CUSTOM"].size()), 1);
        QCOMPARE(int(x->pictureList().size()), 2);
    };
    if (ext == "m4a") {
        TagLib::MP4::File file(encoded.constData());
        QCOMPARE(int(file.tag()->item("\251ART").toStringList().size()), 2);
        QVERIFY(file.tag()->contains("----:com.apple.iTunes:CUSTOM"));
        QCOMPARE(int(file.tag()->item("covr").toCoverArtList().size()), 2);
    } else if (ext == "wav") {
        TagLib::RIFF::WAV::File file(encoded.constData());
        QCOMPARE(int(file.ID3v2Tag()->frameList("APIC").size()), 2);
        QCOMPARE(int(file.ID3v2Tag()->frameList("COMM").size()), 1);
        QVERIFY(file.hasInfoTag());
        QCOMPARE(QString::fromUtf8(file.InfoTag()->title().toCString(true)), f.title);
    } else if (ext == "ogg") {
        TagLib::Ogg::Vorbis::File file(encoded.constData());
        checkXiph(file.tag());
    } else {
        TagLib::Ogg::Opus::File file(encoded.constData());
        checkXiph(file.tag());
    }
}

void TestCore::destinationsNeverClobber()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    const QString a = root + "/a.mp3", b = root + "/b.mp3", out = root + "/out/Song.mp3";
    const QSet<QString> originals{ Export::pathKey(a), Export::pathKey(b) };
    for (int collision : { 0, 2 }) {
        QSet<QString> reserved;
        QCOMPARE(Export::resolveDestination(out, a, collision, reserved, originals), out);
        QCOMPARE(Export::resolveDestination(out, b, collision, reserved, originals), root + "/out/Song (2).mp3");
        // El original de otra pista tampoco se sobrescribe.
        QCOMPARE(Export::resolveDestination(b, a, collision, reserved, originals), root + "/b (2).mp3");
    }
    QSet<QString> skip;
    QVERIFY(Export::resolveDestination(b, a, 1, skip, originals).isEmpty());
#ifdef Q_OS_WIN
    QSet<QString> reserved;
    Export::resolveDestination(out, a, 0, reserved, originals);
    QCOMPARE(Export::resolveDestination(root + "/out/song.mp3", b, 0, reserved, originals),
             root + "/out/song (2).mp3");
#endif
}

// Convertir conserva la contraportada y los artistas multiples.
void TestCore::conversionKeepsExtras()
{
    const QString ffmpeg = Converter::resolveFfmpeg();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = dir.path() + "/src.flac";
    QVERIFY(QFile::copy(QStringLiteral(MM_TEST_DATA_DIR "/audio/Lemon.flac"), src));
    QVERIFY(QFile::setPermissions(src, QFile::ReadOwner | QFile::WriteOwner));
    {
        TagLib::FLAC::File file(QFile::encodeName(src).constData());
        auto *x = file.xiphComment(true);
        x->addField("ARTIST", "Uno", true);
        x->addField("ARTIST", "Dos", false);
        file.removePictures();
        for (auto type : { TagLib::FLAC::Picture::BackCover, TagLib::FLAC::Picture::FrontCover }) {
            auto *p = new TagLib::FLAC::Picture;
            p->setType(type);
            p->setMimeType("image/jpeg");
            p->setData(TagLib::ByteVector(type == TagLib::FLAC::Picture::FrontCover
                                              ? "\xFF\xD8\xFF\xE0" : "\xFF\xD8\xFF\xE2", 4));
            file.addPicture(p);
        }
        QVERIFY(file.save());
    }
    QString err;
    TrackFields fields;
    QVERIFY2(TagIO::read(src, "flac", &fields, &err), qPrintable(err));

    for (const QString &fmt : Converter::targetFormats()) {
        if (fmt == QLatin1String("flac"))
            continue;
        const QString ext = Converter::outputExtension(fmt);
        const QString dest = dir.path() + "/out." + ext;
        ConvertItem item;
        item.sourcePath = src;
        item.destPath = dest;
        item.fields = fields;
        ConvertReport report;
        ConversionWorker worker(ffmpeg, Converter::profileOptions(fmt, 1), { item });
        QObject::connect(&worker, &ConversionWorker::finished, &worker,
                         [&](const ConvertReport &r) { report = r; });
        worker.run();
        QCOMPARE(report.outcomes.size(), 1);
        QVERIFY2(report.outcomes.first().status == ConvertOutcome::Status::Ok,
                 qPrintable(fmt + ": " + report.outcomes.first().message));

        TrackFields got;
        QVERIFY2(TagIO::read(dest, ext, &got, &err), qPrintable(fmt + ": " + err));
        QCOMPARE(got.cover, fields.cover);
        QVERIFY2((got.artist.contains("Uno") && got.artist.contains("Dos"))
                     || got.artist == QStringLiteral("Uno"),
                 qPrintable(fmt + ": " + got.artist));
        const QByteArray encoded = QFile::encodeName(dest);
        int pictures = 0;
        if (ext == "mp3") {
            TagLib::MPEG::File file(encoded.constData());
            pictures = int(file.ID3v2Tag()->frameList("APIC").size());
            QVERIFY(got.artist.contains("Dos"));
        } else if (ext == "wav") {
            TagLib::RIFF::WAV::File file(encoded.constData());
            pictures = int(file.ID3v2Tag()->frameList("APIC").size());
            QVERIFY(got.artist.contains("Dos"));
        } else if (ext == "m4a") {
            TagLib::MP4::File file(encoded.constData());
            pictures = int(file.tag()->item("covr").toCoverArtList().size());
            QCOMPARE(int(file.tag()->item("\251ART").toStringList().size()), 2);
        } else if (ext == "ogg") {
            TagLib::Ogg::Vorbis::File file(encoded.constData());
            pictures = int(file.tag()->pictureList().size());
            QCOMPARE(int(file.tag()->fieldListMap()["ARTIST"].size()), 2);
        } else {
            TagLib::Ogg::Opus::File file(encoded.constData());
            pictures = int(file.tag()->pictureList().size());
            QCOMPARE(int(file.tag()->fieldListMap()["ARTIST"].size()), 2);
        }
        QCOMPARE(pictures, 2);
    }
}

void TestCore::revertRestoresOriginal()
{
    Track t;
    t.original.title = QStringLiteral("夜");
    t.original.lyrics = QStringLiteral("letra");
    t.original.year = 2020;
    t.current = t.original;

    // Conversion y despues edicion manual: se vuelve al valor original.
    t.current.title = QStringLiteral("yoru (mix)");
    t.converted = true;
    t.current.lyrics.clear();
    t.current.year = 1999;
    QVERIFY(TrackUtil::fieldChanged(t, Field::Title));
    QVERIFY(TrackUtil::fieldChanged(t, Field::Year));
    QVERIFY(!TrackUtil::fieldChanged(t, Field::Artist));

    TrackUtil::revertField(t, Field::Title);
    TrackUtil::revertField(t, Field::Lyrics);
    TrackUtil::revertField(t, Field::Year);
    QCOMPARE(t.current.title, t.original.title);
    QCOMPARE(t.current.lyrics, t.original.lyrics);
    QCOMPARE(t.current.year, 2020);
    QVERIFY(!t.converted);
    QVERIFY(!t.isModified());

    t.current.cover = QByteArray("x");
    t.coverStored = t.coverDirty = true;
    t.invalidateCache();
    QVERIFY(t.isModified());
    TrackUtil::revertCover(t);
    QVERIFY(!t.coverStored && t.current.cover.isEmpty());
    QVERIFY(!t.isModified());
}

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
