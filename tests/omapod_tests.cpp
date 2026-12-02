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

    // ---- the session, on its own thread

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

        // The FLAC went on as AAC.
        const Track flac = added.at(1).at(2).value<Track>();
        QCOMPARE(flac.title, QString("Second Wind"));
        QCOMPARE(flac.fileType, QString("AAC audio file"));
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
