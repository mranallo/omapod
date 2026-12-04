#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "artprovider.h"
#include "backend.h"
#include "devices.h"
#include "ipoddb.h"
#include "media.h"
#include "models.h"
#include "session.h"
#include "theme.h"
#include "translator.h"

// Everything here runs on a made-up iPod in a temporary folder, with music
// made by ffmpeg on the spot: never a real iPod, never real music.
class OmapodTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qRegisterMetaType<Track>();
        qRegisterMetaType<QVector<Track>>();
        qRegisterMetaType<QVector<Playlist>>();
        qRegisterMetaType<DeviceInfo>();
        qRegisterMetaType<QList<quint64>>();
        QVERIFY(m_music.isValid());
        QVERIFY2(Media::toolsPresent(nullptr), "ffmpeg and ffprobe are needed for the tests");
        m_mp3 = tone("one.mp3", 440, {"-c:a", "libmp3lame", "-b:a", "96k"},
                     {{"title", "First Light"}, {"artist", "Test Band"}, {"album", "Demo"}, {"track", "1/2"}, {"date", "2020-05-01"}});
        m_flac = tone("two.flac", 550, {"-c:a", "flac"},
                      {{"title", "Second Wind"}, {"artist", "Test Band"}, {"album", "Demo"}, {"track", "2"}, {"tracktotal", "2"}});
        m_m4b = tone("book.m4b", 330, {"-c:a", "aac", "-b:a", "64k", "-f", "ipod"},
                     {{"title", "Chapter One"}, {"artist", "Narrator"}, {"album", "A Long Story"}});
        QVERIFY(QFileInfo(m_mp3).size() > 0);
        QVERIFY(QFileInfo(m_flac).size() > 0);
        QVERIFY(QFileInfo(m_m4b).size() > 0);
    }

    // ---- media rules

    void probeReadsTags()
    {
        const Media::Probe probe = Media::probe(m_mp3);
        QVERIFY(probe.ok);
        QCOMPARE(probe.codec, QString("mp3"));
        const Track track = Media::describe(m_mp3, probe);
        QCOMPARE(track.title, QString("First Light"));
        QCOMPARE(track.artist, QString("Test Band"));
        QCOMPARE(track.trackNumber, 1);
        QCOMPARE(track.trackCount, 2);
        QCOMPARE(track.year, 2020);
        QVERIFY(qAbs(track.lengthMs - 3000) < 200);
    }

    void plansFollowWhatTheIpodPlays()
    {
        Media::Plan plan;
        QString error;
        QVERIFY(Media::plan(m_mp3, Media::probe(m_mp3), &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Copy));
        QCOMPARE(plan.fileType, QString("MPEG audio file"));
        QVERIFY(Media::plan(m_flac, Media::probe(m_flac), &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));
        QCOMPARE(int(plan.target), int(Media::Target::AppleLossless));
        QCOMPARE(plan.fileType, QString("Apple Lossless audio file"));
        QVERIFY(Media::plan(m_m4b, Media::probe(m_m4b), &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Copy));
        QCOMPARE(Media::describe(m_m4b, Media::probe(m_m4b)).mediaType, MediaType::Audiobook);

        Media::Probe hiRes;
        hiRes.ok = true;
        hiRes.codec = "mp3";
        hiRes.sampleRate = 96000;
        QVERIFY(Media::plan("x.mp3", hiRes, &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));
        QVERIFY(!Media::plan("x.txt", Media::Probe(), &plan, &error));
    }

    void earlyShufflesGetNoLossless()
    {
        Media::Plan plan;
        QString error;
        Media::Probe alac;
        alac.ok = true;
        alac.codec = "alac";
        alac.bits = 16;
        alac.sampleRate = 44100;
        QVERIFY(Media::plan("x.m4a", alac, &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Copy));
        QVERIFY(Media::plan("x.m4a", alac, &plan, &error, false));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));
        QCOMPARE(plan.fileType, QString("AAC audio file"));

        Media::Probe aiff = alac;
        aiff.codec = "pcm_s16be";
        QVERIFY(Media::plan("x.aiff", aiff, &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Copy));
        QVERIFY(Media::plan("x.aiff", aiff, &plan, &error, false));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));

        // What a shuffle does play goes on as it is.
        QVERIFY(Media::plan(m_mp3, Media::probe(m_mp3), &plan, &error, false));
        QCOMPARE(int(plan.mode), int(Media::Mode::Copy));

        // Lossless music it can't play becomes the best AAC it can.
        QVERIFY(Media::plan(m_flac, Media::probe(m_flac), &plan, &error, false));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));
        QCOMPARE(int(plan.target), int(Media::Target::BestAac));
        QVERIFY(Media::convertArguments(m_flac, Media::probe(m_flac), plan, "out.m4a").join(' ').contains("-b:a 320k"));
    }

    void losslessStaysLossless()
    {
        Media::Plan plan;
        QString error;
        // Studio masters: more bits and a higher rate than an iPod plays.
        Media::Probe master;
        master.ok = true;
        master.codec = "flac";
        master.bits = 24;
        master.sampleRate = 96000;
        master.channels = 2;
        QVERIFY(Media::plan("x.flac", master, &plan, &error));
        QCOMPARE(int(plan.target), int(Media::Target::AppleLossless));
        const QString args = Media::convertArguments("x.flac", master, plan, "out.m4a").join(' ');
        QVERIFY2(args.contains("-c:a alac"), qPrintable(args));
        QVERIFY2(args.contains("osf=s16p"), qPrintable(args));
        QVERIFY2(args.contains("osr=48000"), qPrintable(args));

        Media::Probe alac = master;
        alac.codec = "alac";
        QVERIFY(Media::plan("x.m4a", alac, &plan, &error));
        QCOMPARE(int(plan.mode), int(Media::Mode::Convert));
        QCOMPARE(int(plan.target), int(Media::Target::AppleLossless));

        Media::Probe wav = master;
        wav.codec = "pcm_s24le";
        wav.sampleRate = 44100;
        QVERIFY(Media::plan("x.wav", wav, &plan, &error));
        QCOMPARE(int(plan.target), int(Media::Target::AppleLossless));
        QVERIFY(!Media::convertArguments("x.wav", wav, plan, "out.m4a").join(' ').contains("osr="));

        // Lossy music isn't made bigger than it needs to be.
        Media::Probe ogg;
        ogg.ok = true;
        ogg.codec = "vorbis";
        ogg.sampleRate = 44100;
        QVERIFY(Media::plan("x.ogg", ogg, &plan, &error));
        QCOMPARE(int(plan.target), int(Media::Target::Aac));
        QVERIFY(Media::convertArguments("x.ogg", ogg, plan, "out.m4a").join(' ').contains("-b:a 256k"));
    }

    void flacBecomesAppleLosslessUnchanged()
    {
        // The music itself comes through bit for bit.
        const Media::Probe probe = Media::probe(m_flac);
        Media::Plan plan;
        QString error;
        QVERIFY(Media::plan(m_flac, probe, &plan, &error));
        const QString out = m_music.filePath("two.m4a");
        QVERIFY2(Media::convert(m_flac, probe, plan, out, &error), qPrintable(error));
        const Media::Probe converted = Media::probe(out);
        QCOMPARE(converted.codec, QString("alac"));
        QCOMPARE(converted.tags.value("title"), QString("Second Wind"));
        auto pcm = [](const QString &file) {
            QProcess ffmpeg;
            ffmpeg.start("ffmpeg", {"-v", "error", "-i", file, "-map", "0:a:0", "-f", "s16le", "-"});
            ffmpeg.waitForFinished(30000);
            return ffmpeg.readAllStandardOutput();
        };
        const QByteArray original = pcm(m_flac);
        QVERIFY(!original.isEmpty());
        QCOMPARE(pcm(out), original);
    }

    void textFollowsTheDesktopSize()
    {
        QCOMPARE(Theme::textScaleFor(1.0, "Adwaita Sans 11"), 1.0);
        QVERIFY(qAbs(Theme::textScaleFor(1.1818, "Adwaita Sans 11") - 1.1818) < 1e-6);
        QVERIFY(qAbs(Theme::textScaleFor(1.0, "Cantarell 13") - 13.0 / 11.0) < 1e-6);
        // Unreadable or missing settings leave it as it is.
        QCOMPARE(Theme::textScaleFor(0, ""), 1.0);
        QCOMPARE(Theme::textScaleFor(1.0, "Sans"), 1.0);
        QCOMPARE(Theme::textScaleFor(9.0, "Sans 11"), 2.5);
    }

    void musicFilesWalksFolders()
    {
        const QStringList files = Media::musicFiles({m_music.path()});
        QVERIFY(files.contains(m_mp3));
        QVERIFY(files.contains(m_flac));
        QVERIFY(!files.contains(m_music.filePath("cover.png")));
    }

    // ---- the database

    void databaseAddsListsAndRemoves()
    {
        QTemporaryDir ipod;
        QString error, warning;
        QVERIFY2(IpodDb::initialize(ipod.path(), "MA146", "Test iPod", &error), qPrintable(error));
        IpodDb db;
        QVERIFY2(db.open(ipod.path(), &error), qPrintable(error));
        QCOMPARE(db.name(), QString("Test iPod"));
        QVERIFY(db.device().artwork);

        Track meta = Media::describe(m_mp3, Media::probe(m_mp3));
        meta.fileType = "MPEG audio file";
        const Track added = db.addTrack(meta, m_mp3, {}, &error, &warning);
        QVERIFY2(added.dbid, qPrintable(error));
        QVERIFY(QFileInfo::exists(db.trackFile(added.dbid)));
        QVERIFY(db.write(&error));

        IpodDb again;
        QVERIFY(again.open(ipod.path(), &error));
        QCOMPARE(again.tracks().size(), 1);
        QCOMPARE(again.tracks().first().title, QString("First Light"));
        QCOMPARE(again.tracks().first().dbid, added.dbid);

        const QStringList files = again.removeTracks({added.dbid});
        QCOMPARE(files.size(), 1);
        QVERIFY(again.write(&error));
        QCOMPARE(again.tracks().size(), 0);
    }

    void databaseKeepsPlaylists()
    {
        QTemporaryDir ipod;
        QString error, warning;
        QVERIFY(IpodDb::initialize(ipod.path(), "MA146", "Test iPod", &error));
        IpodDb db;
        QVERIFY(db.open(ipod.path(), &error));
        const Track a = db.addTrack(Media::describe(m_mp3, Media::probe(m_mp3)), m_mp3, {}, &error, &warning);
        const Track b = db.addTrack(Media::describe(m_m4b, Media::probe(m_m4b)), m_m4b, {}, &error, &warning);
        QVERIFY(a.dbid && b.dbid);

        db.setPlaylists({{42, "Road Trip", {b.dbid, a.dbid, b.dbid}}, {7, "Gym", {a.dbid}}});
        QVERIFY(db.write(&error));
        IpodDb again;
        QVERIFY(again.open(ipod.path(), &error));
        QVector<Playlist> lists = again.playlists();
        QCOMPARE(lists.size(), 2);
        QCOMPARE(lists[0].id, quint64(42));
        QCOMPARE(lists[0].name, QString("Road Trip"));
        QCOMPARE(lists[0].tracks, (QVector<quint64>{b.dbid, a.dbid, b.dbid}));
        QCOMPARE(lists[1].name, QString("Gym"));

        // Renamed, reordered, emptied, and one gone.
        again.setPlaylists({{7, "Gym Mix", {}}});
        QVERIFY(again.write(&error));
        IpodDb third;
        QVERIFY(third.open(ipod.path(), &error));
        lists = third.playlists();
        QCOMPARE(lists.size(), 1);
        QCOMPARE(lists[0].name, QString("Gym Mix"));
        QVERIFY(lists[0].tracks.isEmpty());
    }

    void shuffleGetsItsSongListRight()
    {
        QTemporaryDir ipod;
        QString error, warning;
        QVERIFY2(IpodDb::initialize(ipod.path(), "MA546", "Purple", &error), qPrintable(error));
        // A real shuffle has no SysInfo: only its USB id says what it is.
        const QString sysinfo = ipod.filePath("iPod_Control/Device/SysInfo");
        QFile::remove(sysinfo);
        {
            IpodDb unknown;
            QVERIFY(unknown.open(ipod.path(), &error));
            QVERIFY(!unknown.device().shuffle);
        }

        IpodDb db;
        QVERIFY2(db.open(ipod.path(), &error, 0x1301), qPrintable(error));
        const DeviceInfo device = db.device();
        QVERIFY(device.shuffle);
        QVERIFY(!device.playlists);
        QVERIFY(!device.lossless);
        QVERIFY(!device.artwork);
        // The model nearest its size: a temporary folder is on a big disk.
        QCOMPARE(device.capacityGb, 2.0);

        // Added out of order: the shuffle plays them by artist, album and track.
        Track second = Media::describe(m_mp3, Media::probe(m_mp3));
        second.title = "Second";
        second.trackNumber = 2;
        second.fileType = "MPEG audio file";
        Track first = second;
        first.title = "First";
        first.trackNumber = 1;
        Track other = second;
        other.title = "Elsewhere";
        other.artist = "Another Band";
        other.trackNumber = 9;
        Track book = Media::describe(m_m4b, Media::probe(m_m4b));
        book.fileType = "AAC audio file";
        const Track b = db.addTrack(book, m_m4b, {}, &error, &warning);
        QVERIFY2(b.dbid, qPrintable(error));
        QVERIFY(db.addTrack(second, m_mp3, {}, &error, &warning).dbid);
        QVERIFY(db.addTrack(other, m_mp3, {}, &error, &warning).dbid);
        QVERIFY(db.addTrack(first, m_mp3, {}, &error, &warning).dbid);
        QVERIFY2(db.write(&error), qPrintable(error));

        QFile file(ipod.filePath("iPod_Control/iTunes/iTunesSD"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray sd = file.readAll();
        QCOMPARE(sd.size(), 18 + 4 * 558);
        QCOMPARE(int(uchar(sd[2])), 4);
        QStringList order;
        QList<int> playsWhenShuffling, volume;
        for (int i = 0; i < 4; ++i) {
            const QByteArray entry = sd.mid(18 + i * 558, 558);
            const QString path = QString::fromUtf16(reinterpret_cast<const char16_t *>(entry.constData() + 0x21), 261)
                                     .section(QChar(0), 0, 0);
            for (const Track &t : db.tracks())
                if (db.trackFile(t.dbid).endsWith(path.mid(1)))
                    order << t.title;
            playsWhenShuffling << int(entry[0x22b]);
            volume << int(entry[0x1a]);
        }
        QCOMPARE(order, (QStringList{"Elsewhere", "Chapter One", "First", "Second"}));
        // Songs play in shuffle mode; the audiobook doesn't, as iTunes has it.
        QCOMPARE(playsWhenShuffling, (QList<int>{1, 0, 1, 1}));
        QCOMPARE(volume, (QList<int>{0, 0, 0, 0}));
        // What it is was saved where every program that uses libgpod looks.
        IpodDb again;
        QVERIFY(again.open(ipod.path(), &error));
        QVERIFY(again.device().shuffle);
        QVERIFY(QFileInfo::exists(sysinfo));
    }

    // ---- the session, on its own thread

    void playedShuffleOpensWithItsPlayCounts()
    {
        // A 2nd-generation shuffle that has been played leaves its play counts
        // in an iTunesStats of its own old format, which libgpod reads right
        // only when it knows the model before it parses.
        QTemporaryDir ipod;
        QString error, warning;
        QVERIFY2(IpodDb::initialize(ipod.path(), "MA546", "Purple", &error), qPrintable(error));
        {
            IpodDb db;
            QVERIFY2(db.open(ipod.path(), &error, 0x1301), qPrintable(error));
            Track song = Media::describe(m_mp3, Media::probe(m_mp3));
            song.fileType = "MPEG audio file";
            for (const char *title : {"One", "Two"}) {
                song.title = title;
                QVERIFY2(db.addTrack(song, m_mp3, {}, &error, &warning).dbid, qPrintable(error));
            }
            QVERIFY2(db.write(&error), qPrintable(error));
        }
        // As it comes from the shop: no SysInfo.
        QFile::remove(ipod.filePath("iPod_Control/Device/SysInfo"));
        QByteArray stats(6 + 2 * 18, '\0');
        stats[0] = 2;      // two entries, 18 bytes each
        stats[6] = 18;
        stats[6 + 18] = 18;
        stats[6 + 12] = 3; // the first song played three times
        const QString statsPath = ipod.filePath("iPod_Control/iTunes/iTunesStats");
        write(statsPath, stats);

        IpodDb db;
        QVERIFY2(db.open(ipod.path(), &error, 0x1301), qPrintable(error));
        QVERIFY(db.device().shuffle);
        QCOMPARE(db.tracks().size(), 2);
        int plays = 0;
        for (const Track &t : db.tracks())
            plays += t.plays;
        QCOMPARE(plays, 3);
        // Reading it wrote nothing to it.
        QVERIFY(!QFile::exists(ipod.filePath("iPod_Control/Device/SysInfo")));
        QCOMPARE(QFileInfo(statsPath).size(), stats.size());
    }

    void sessionAddsConvertsAndSkipsDuplicates()
    {
        QTemporaryDir ipod, data;
        QString error;
        QVERIFY(IpodDb::initialize(ipod.path(), "MA146", "Test iPod", &error));

        QThread thread;
        auto *session = new Session(ipod.path(), "test", data.filePath("data"), data.filePath("cache"));
        session->moveToThread(&thread);
        QSignalSpy opened(session, &Session::opened);
        QSignalSpy added(session, &Session::added);
        QSignalSpy skipped(session, &Session::skipped);
        QSignalSpy finished(session, &Session::addsFinished);
        QSignalSpy saved(session, &Session::saved);
        thread.start();
        auto stop = qScopeGuard([&] {
            if (thread.isRunning()) {
                QMetaObject::invokeMethod(session, &Session::close, Qt::BlockingQueuedConnection);
                thread.quit();
                thread.wait();
            }
            delete session;
        });
        QMetaObject::invokeMethod(session, &Session::open, Qt::QueuedConnection);
        QTRY_COMPARE(opened.size(), 1);

        // The same song again, under another name.
        const QString copy = m_music.filePath("copy.mp3");
        QFile::remove(copy);
        QVERIFY(QFile::copy(m_mp3, copy));
        QMetaObject::invokeMethod(session, [session, this, copy] { session->add(1, {m_mp3, m_flac, copy}); },
                                  Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 30000);
        QCOMPARE(added.size(), 2);
        QCOMPARE(skipped.size(), 1);
        QTRY_VERIFY(saved.size() >= 1);

        // The FLAC went on as Apple Lossless.
        const Track flac = added.at(1).at(2).value<Track>();
        QCOMPARE(flac.title, QString("Second Wind"));
        QCOMPARE(flac.fileType, QString("Apple Lossless audio file"));
        QVERIFY(QDir(data.filePath("data/backups/test")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1);

        stop.dismiss();
        QMetaObject::invokeMethod(session, &Session::close, Qt::BlockingQueuedConnection);
        thread.quit();
        thread.wait();
        delete session;

        IpodDb db;
        QVERIFY(db.open(ipod.path(), &error));
        QCOMPARE(db.tracks().size(), 2);
    }

    // ---- the window's side: playlists and undo

    void backendEditsPlaylistsAndUndoes()
    {
        QTemporaryDir ipod, data;
        QString error, warning;
        QVERIFY(IpodDb::initialize(ipod.path(), "MA146", "Test iPod", &error));
        {
            IpodDb db;
            QVERIFY(db.open(ipod.path(), &error));
            QVERIFY(db.addTrack(Media::describe(m_mp3, Media::probe(m_mp3)), m_mp3, {}, &error, &warning).dbid);
            QVERIFY(db.addTrack(Media::describe(m_m4b, Media::probe(m_m4b)), m_m4b, {}, &error, &warning).dbid);
            QVERIFY(db.write(&error));
        }

        auto *art = new ArtProvider();
        Backend backend(nullptr, art);
        backend.setFolders(data.filePath("data"), data.filePath("cache"));
        backend.devices()->setExtraMounts({ipod.path()}, true);
        backend.devices()->rescan();
        QTRY_COMPARE(backend.state(), QString("ready"));
        QCOMPARE(backend.songCount(), 1);
        QCOMPARE(backend.audiobookCount(), 1);
        QCOMPARE(backend.ipodName(), QString("Test iPod"));

        QStringList ids;
        for (const Track &t : backend.trackData())
            ids << QString::number(t.dbid);
        const QString list = backend.createPlaylist("Road Trip", ids);
        QCOMPARE(backend.playlists()->count(), 1);
        backend.renamePlaylist(list, "Long Drive");
        QCOMPARE(backend.playlistName(list), QString("Long Drive"));
        QVERIFY(backend.canUndo());
        backend.undo();
        QCOMPARE(backend.playlistName(list), QString("Road Trip"));
        backend.redo();
        QCOMPARE(backend.playlistName(list), QString("Long Drive"));

        backend.showView("playlist", list);
        QCOMPARE(backend.songs()->count(), 2);
        const QString first = backend.songs()->idAt(0);
        backend.moveInPlaylist(list, {0}, 2);
        QCOMPARE(backend.songs()->idAt(1), first);
        backend.removeFromPlaylist(list, {1});
        QCOMPARE(backend.songs()->count(), 1);

        backend.deletePlaylist(list);
        QCOMPARE(backend.playlists()->count(), 0);
        QCOMPARE(backend.view(), QString("songs"));
        backend.undo();
        QCOMPARE(backend.playlists()->count(), 1);

        // Written to the iPod once the window settles.
        QTRY_VERIFY_WITH_TIMEOUT(!backend.unsaved(), 5000);
        backend.finish();
        IpodDb db;
        QVERIFY(db.open(ipod.path(), &error));
        QCOMPARE(db.playlists().size(), 1);
        QCOMPARE(db.playlists().first().name, QString("Long Drive"));
        QCOMPARE(db.playlists().first().tracks.size(), 1);
    }

    void searchFiltersSongs()
    {
        QTemporaryDir ipod, data;
        QString error, warning;
        QVERIFY(IpodDb::initialize(ipod.path(), "MA146", "Test iPod", &error));
        {
            IpodDb db;
            QVERIFY(db.open(ipod.path(), &error));
            QVERIFY(db.addTrack(Media::describe(m_mp3, Media::probe(m_mp3)), m_mp3, {}, &error, &warning).dbid);
            Track other = Media::describe(m_mp3, Media::probe(m_mp3));
            other.title = "Something Else";
            other.artist = "Another Band";
            QVERIFY(db.addTrack(other, m_mp3, {}, &error, &warning).dbid);
            QVERIFY(db.write(&error));
        }
        auto *art = new ArtProvider();
        Backend backend(nullptr, art);
        backend.setFolders(data.filePath("data"), data.filePath("cache"));
        backend.devices()->setExtraMounts({ipod.path()}, true);
        backend.devices()->rescan();
        QTRY_COMPARE(backend.state(), QString("ready"));
        QCOMPARE(backend.songs()->count(), 2);
        backend.setQuery("another");
        QTRY_COMPARE(backend.songs()->count(), 1);
        backend.setQuery("test light");
        QTRY_COMPARE(backend.songs()->count(), 1);
        backend.setQuery("");
        QTRY_COMPARE(backend.songs()->count(), 2);
        QCOMPARE(backend.albums()->count(), 2);

        // The sidebar's count is the iPod's, whatever the search shows.
        backend.setQuery("another");
        QTRY_COMPARE(backend.albums()->count(), 1);
        QCOMPARE(backend.albumCount(), 2);

        // Dragging an album carries its songs.
        const QString key = backend.albums()->data(backend.albums()->index(0, 0),
                                                   backend.albums()->roleNames().key("albumKey")).toString();
        const QStringList ids = backend.albumSongIds(key);
        QCOMPARE(ids.size(), 1);
        QCOMPARE(backend.trackData().value(ids.first().toULongLong()).artist, QString("Another Band"));
    }

    void backendShowsEveryIpodAndCopiesBetweenThem()
    {
        QTemporaryDir classic, shuffle, data;
        QString error, warning;
        QVERIFY(IpodDb::initialize(classic.path(), "MA146", "Classic", &error));
        QVERIFY(IpodDb::initialize(shuffle.path(), "MA546", "Shuffle", &error));
        {
            IpodDb db;
            QVERIFY(db.open(classic.path(), &error));
            QVERIFY(db.addTrack(Media::describe(m_mp3, Media::probe(m_mp3)), m_mp3, {}, &error, &warning).dbid);
            Track renamed = Media::describe(m_mp3, Media::probe(m_mp3));
            renamed.title = "Known Only Here";
            QVERIFY(db.addTrack(renamed, m_mp3, {}, &error, &warning).dbid);
            QVERIFY(db.write(&error));
        }

        auto *art = new ArtProvider();
        Backend backend(nullptr, art);
        backend.setFolders(data.filePath("data"), data.filePath("cache"));
        backend.devices()->setExtraMounts({classic.path(), shuffle.path()}, true);
        backend.devices()->rescan();
        QTRY_COMPARE(backend.ipods()->count(), 2);
        QTRY_COMPARE(backend.state(), QString("ready"));
        QCOMPARE(backend.ipodName(), QString("Classic"));
        QCOMPARE(backend.songCount(), 2);
        QVERIFY(backend.playlistsSupported());

        // Each iPod keeps its own undo.
        QVERIFY(!backend.createPlaylist("Mine").isEmpty());
        QVERIFY(backend.canUndo());

        backend.selectIpod(shuffle.path());
        QTRY_COMPARE(backend.state(), QString("ready"));
        QCOMPARE(backend.ipodName(), QString("Shuffle"));
        QVERIFY(backend.shuffle());
        QVERIFY(!backend.playlistsSupported());
        QCOMPARE(backend.songCount(), 0);
        QVERIFY(!backend.canUndo());
        QVERIFY(backend.createPlaylist("Nope").isEmpty());

        backend.nextIpod();
        QCOMPARE(backend.ipodName(), QString("Classic"));
        QVERIFY(backend.canUndo());
        QCOMPARE(backend.playlists()->count(), 1);

        // Copied across, with what the classic's database knows about them.
        QStringList ids;
        for (const Track &t : backend.trackData())
            ids << QString::number(t.dbid);
        backend.copyToIpod(shuffle.path(), ids);
        QTRY_VERIFY_WITH_TIMEOUT(backend.anyAdding(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.anyAdding(), 30000);
        backend.selectIpod(shuffle.path());
        QTRY_COMPARE(backend.songCount(), 2);
        QStringList titles;
        for (const Track &t : backend.trackData())
            titles << t.title;
        titles.sort();
        QCOMPARE(titles, (QStringList{"First Light", "Known Only Here"}));
        QTRY_VERIFY_WITH_TIMEOUT(!backend.unsaved(), 10000);

        // Ejecting the one shown turns the window to the other.
        backend.eject();
        QTRY_COMPARE(backend.ipods()->count(), 1);
        QCOMPARE(backend.state(), QString("ready"));
        QCOMPARE(backend.ipodName(), QString("Classic"));

        backend.finish();
        IpodDb db;
        QVERIFY(db.open(shuffle.path(), &error));
        QCOMPARE(db.tracks().size(), 2);
        QVERIFY(QFileInfo(shuffle.filePath("iPod_Control/iTunes/iTunesSD")).size() == 18 + 2 * 558);
    }

    // ---- albums

    void albumsGatherCompilationsAndSoundtracks()
    {
        QHash<quint64, Track> store;
        quint64 next = 1;
        auto add = [&](const QString &album, const QString &artist, int number, int year = 0, bool compilation = false,
                       const QString &albumArtist = {}) {
            Track t = track(next++);
            t.album = album;
            t.artist = artist;
            t.albumArtist = albumArtist;
            t.trackNumber = number;
            t.year = year;
            t.compilation = compilation;
            t.title = QStringLiteral("Song %1").arg(t.dbid);
            store.insert(t.dbid, t);
            return t.dbid;
        };
        // Marked as a compilation, one artist a song.
        const quint64 box1 = add("The 80's Pop Culture Box", "Devo", 1, 2002, true);
        const quint64 box2 = add("The 80's Pop Culture Box", "Queen", 2, 2002, true);
        add("The 80's Pop Culture Box", "Blondie", 3, 2002, true);
        // Marked, with one song carrying an album artist of its own.
        const quint64 mile1 = add("8 Mile", "Eminem", 1, 2002, true, "Eminem");
        const quint64 mile2 = add("8 Mile", "50 Cent", 2, 2002, true);
        // A soundtrack never marked as one: its numbers fit together.
        const quint64 lost1 = add("Lost in Translation", "Kevin Shields", 2, 2003);
        add("Lost in Translation", "Kevin Shields", 6, 2003);
        const quint64 lost2 = add("Lost in Translation", "Air", 12, 2003);
        const quint64 lost3 = add("Lost in Translation", "Phoenix", 7);
        // An album artist, and songs without one that fill its gaps.
        const quint64 great1 = add("Great Expectations", "Original Soundtrack", 1, 1998, false, "Original Soundtrack");
        const quint64 great2 = add("Great Expectations", "Chris Cornell", 4);
        // Three artists' own Greatest Hits, one wrongly marked as a compilation:
        // their numbers clash, so they stay apart.
        const quint64 journey = add("Greatest Hits", "Journey", 1, 0, true);
        add("Greatest Hits", "Journey", 2, 0, true);
        const quint64 petty = add("Greatest Hits", "Tom Petty", 1);
        add("Greatest Hits", "Tom Petty", 2);
        const quint64 guns = add("Greatest Hits", "Guns N' Roses", 2, 1987);
        // Unnumbered songs of two artists with one album name: nothing says
        // they're one album.
        const quint64 single1 = add("Hits", "Artist One", 0);
        const quint64 single2 = add("Hits", "Artist Two", 0);
        // A compilation with two songs numbered alike still goes together, and
        // so do the songs that would fit either part.
        const quint64 gump1 = add("Forrest Gump", "Elvis Presley", 1, 0, true);
        const quint64 gump2 = add("Forrest Gump", "The Doors", 1, 0, true);
        const quint64 gump3 = add("Forrest Gump", "The Four Tops", 8, 0, true);
        // Mostly one artist's: shown under them.
        const quint64 rings1 = add("The Two Towers", "Howard Shore", 1, 2002);
        add("The Two Towers", "Howard Shore", 2, 2002);
        const quint64 rings2 = add("The Two Towers", "Elizabeth Fraser", 3, 2002);
        // No album name: each artist's own.
        const quint64 none1 = add("", "Taylor Swift", 1);
        const quint64 none2 = add("", "Rilo Kiley", 3);

        const AlbumGroups groups = groupAlbums(store);
        auto key = [&](quint64 dbid) { return groups.keyOf(store[dbid]); };
        auto shown = [&](quint64 dbid) { return groups.artists.value(key(dbid)); };

        QCOMPARE(key(box1), key(box2));
        QCOMPARE(shown(box1), QString("Various Artists"));
        QCOMPARE(key(mile1), key(mile2));
        QCOMPARE(shown(mile1), QString("Various Artists"));
        QCOMPARE(key(lost1), key(lost2));
        QCOMPARE(key(lost1), key(lost3));
        QCOMPARE(shown(lost1), QString("Various Artists"));
        QCOMPARE(key(great1), key(great2));
        QCOMPARE(shown(great1), QString("Original Soundtrack"));
        QCOMPARE(shown(journey), QString("Journey"));
        QVERIFY(key(journey) != key(petty));
        QVERIFY(key(journey) != key(guns));
        QVERIFY(key(petty) != key(guns));
        QCOMPARE(shown(petty), QString("Tom Petty"));
        QVERIFY(key(single1) != key(single2));
        QVERIFY(key(none1) != key(none2));
        QCOMPARE(key(gump1), key(gump2));
        QCOMPARE(key(gump1), key(gump3));
        QCOMPARE(key(rings1), key(rings2));
        QCOMPARE(shown(rings1), QString("Howard Shore"));
        QCOMPARE(groups.artists.size(), 13);

        // Within an album, songs go by disc and track whoever sings them.
        QVERIFY(Order::albumKey(store[lost1]) < Order::albumKey(store[lost3]));
        QVERIFY(Order::albumKey(store[lost3]) < Order::albumKey(store[lost2]));
    }

    // ---- the list model's diffing

    void keyedModelMovesRatherThanResets()
    {
        QHash<quint64, Track> store;
        for (quint64 i = 1; i <= 50; ++i)
            store.insert(i, track(i));
        SongModel model(&store);
        QVector<quint64> rows;
        for (quint64 i = 1; i <= 50; ++i)
            rows << i;
        model.setRows(rows);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);

        QVector<quint64> next = rows;
        next.move(2, 40);
        next.insert(10, 99);
        store.insert(99, track(99));
        next.removeAll(5);
        model.setRows(next);
        QCOMPARE(reset.size(), 0);
        QVERIFY(inserted.size() >= 1);
        QVERIFY(removed.size() >= 1);
        QCOMPARE(model.keys().size(), next.size());
        for (int i = 0; i < next.size(); ++i)
            QCOMPARE(model.keys()[i].first, next[i]);
    }

    void selectionFollowsClicks()
    {
        QHash<quint64, Track> store;
        QVector<quint64> rows;
        for (quint64 i = 1; i <= 10; ++i) {
            store.insert(i, track(i));
            rows << i;
        }
        SongModel model(&store);
        model.setRows(rows);
        model.click(2, 0);
        model.click(5, Qt::ShiftModifier);
        QCOMPARE(model.selectedCount(), 4);
        model.click(3, Qt::ControlModifier);
        QCOMPARE(model.selectedCount(), 3);
        QCOMPARE(model.selectedIds(), (QStringList{"3", "5", "6"}));
        rows.removeAll(5);
        model.setRows(rows);
        QCOMPARE(model.selectedCount(), 2);
    }

    // ---- devices

    void mountinfoFindsIpodFileSystems()
    {
        const QByteArray text =
            "36 35 98:0 / /mnt/disk rw,noatime master:1 - ext4 /dev/sda1 rw\n"
            "40 35 8:17 / /run/media/me/MY\\040IPOD rw,nosuid,nodev - vfat /dev/sdb2 rw,uid=1000\n"
            "41 35 8:33 / /run/media/me/OLD ro,nosuid - hfsplus /dev/sdc2 ro\n";
        const QVector<IpodMount> mounts = DeviceWatcher::parseMountinfo(text);
        QCOMPARE(mounts.size(), 2);
        QCOMPARE(mounts[0].mountpoint, QString("/run/media/me/MY IPOD"));
        QCOMPARE(mounts[0].device, QString("/dev/sdb2"));
        QVERIFY(mounts[0].writable);
        QVERIFY(!mounts[1].writable);
    }

    void ipodIdComesFromSysInfo()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("iPod_Control/Device");
        write(dir.filePath("iPod_Control/Device/SysInfo"), "BoardHwName: iPod\npszSerialNumber: 8K1234ABCD\n");
        QCOMPARE(DeviceWatcher::ipodId(dir.path()), QString("8K1234ABCD"));
        QTemporaryDir empty;
        QVERIFY(DeviceWatcher::ipodId(empty.path()).startsWith("mount-"));
    }

    void usbProductComesFromSysfs()
    {
        QTemporaryDir sys;
        QDir root(sys.path());
        const QString usb = "devices/pci0000:00/usb3/3-1";
        QVERIFY(root.mkpath(usb + "/3-1:1.0/host0/target0:0:0/0:0:0:0/block/sdz"));
        QVERIFY(root.mkpath("class/block"));
        write(sys.filePath(usb + "/idVendor"), "05ac\n");
        write(sys.filePath(usb + "/idProduct"), "1301\n");
        QVERIFY(QFile::link(sys.filePath(usb + "/3-1:1.0/host0/target0:0:0/0:0:0:0/block/sdz"),
                            sys.filePath("class/block/sdz")));
        QCOMPARE(DeviceWatcher::usbProduct("/dev/sdz", sys.path()), 0x1301);
        QCOMPARE(DeviceWatcher::usbProduct("/dev/sdy", sys.path()), 0);
        write(sys.filePath(usb + "/idVendor"), "0781\n");
        QCOMPARE(DeviceWatcher::usbProduct("/dev/sdz", sys.path()), 0);
    }

    void blockDevicesFindWholeDiskShuffles()
    {
        const QByteArray json = R"({"blockdevices": [
            {"path": "/dev/sda", "pkname": null, "type": "disk", "fstype": "vfat", "label": "PURPLE IPOD",
             "mountpoint": null, "model": "iPod", "vendor": "Apple   "},
            {"path": "/dev/sdb", "pkname": null, "type": "disk", "fstype": null, "label": null,
             "mountpoint": null, "model": "iPod", "vendor": "Apple   "},
            {"path": "/dev/sdb1", "pkname": "sdb", "type": "part", "fstype": null, "label": null,
             "mountpoint": null, "model": null, "vendor": null},
            {"path": "/dev/sdb2", "pkname": "sdb", "type": "part", "fstype": "vfat", "label": "CLASSIC",
             "mountpoint": "/run/media/me/CLASSIC", "model": null, "vendor": null},
            {"path": "/dev/sdc", "pkname": null, "type": "disk", "fstype": "vfat", "label": "STICK",
             "mountpoint": null, "model": "Cruzer", "vendor": "SanDisk "}
        ]})";
        const QVector<DeviceWatcher::BlockDevice> found = DeviceWatcher::parseBlockDevices(json);
        QCOMPARE(found.size(), 2);
        QCOMPARE(found[0].path, QString("/dev/sda"));
        QCOMPARE(found[0].label, QString("PURPLE IPOD"));
        QVERIFY(!found[0].mounted);
        QCOMPARE(found[1].path, QString("/dev/sdb2"));
        QVERIFY(found[1].mounted);
    }

    // ---- theme and language

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(theme.dark());
    }

    void themeReadsPaletteAndMode()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#1e66f5\"\nbackground = \"#eff1f5\"\nforeground = \"#4c4f69\"\nred = \"#d20f39\"\nblue = \"#1e66f5\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#1e66f5"));
        QCOMPARE(theme.background(), QColor("#eff1f5"));
        QVERIFY(!theme.dark());
        QCOMPARE(theme.swatches(), (QStringList{"#d20f39", "#1e66f5"}));
        QCOMPARE(theme.accentForeground(), QColor("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");
        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":6}");
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void catalogsCoverEveryCountedString()
    {
        // The built-in English catalog carries the plural forms.
        Translator translator(QStringLiteral("/nonexistent/language"), QStringLiteral(":/i18n"));
        QCOMPARE(translator.translate("Backend", "Added %n songs", nullptr, 1), QString("Added %n song"));
        QCOMPARE(translator.translate("Backend", "Added %n songs", nullptr, 3), QString("Added %n songs"));
    }

private:
    static Track track(quint64 dbid)
    {
        Track t;
        t.dbid = dbid;
        return t;
    }

    QString tone(const QString &name, int frequency, const QStringList &codec, const QList<QPair<QString, QString>> &tags)
    {
        const QString out = m_music.filePath(name);
        QStringList args{"-v", "error", "-y", "-f", "lavfi", "-i", QStringLiteral("sine=frequency=%1:duration=3").arg(frequency)};
        for (const auto &[key, value] : tags)
            args << "-metadata" << key + "=" + value;
        args << codec << out;
        QProcess::execute("ffmpeg", args);
        return out;
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

    QTemporaryDir m_music;
    QString m_mp3, m_flac, m_m4b;
};

QTEST_MAIN(OmapodTests)
#include "omapod_tests.moc"
