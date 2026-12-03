#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVector>
#include <functional>
#include <memory>
#include <vector>

#include "devices.h"
#include "models.h"
#include "track.h"

class ArtProvider;
class FilePicker;
class Session;
struct CopySource;

// What the window shows and does: the plugged-in iPods, the songs, albums and
// playlists of the one shown, and the actions on them. Every iPod plugged in
// is open at once, each database its own session's, on its own thread; this
// keeps a copy of each to show, and is where playlists are edited (and
// undone), so editing never waits on an iPod. Songs can be added to any of
// them, and copied from the one shown to another.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    Q_PROPERTY(QString mounting READ mounting NOTIFY stateChanged)
    Q_PROPERTY(QString ejectedName READ ejectedName NOTIFY stateChanged)
    Q_PROPERTY(QString ipodName READ ipodName NOTIFY deviceChanged)
    Q_PROPERTY(QString ipodModel READ ipodModel NOTIFY deviceChanged)
    Q_PROPERTY(bool writable READ writable NOTIFY deviceChanged)
    Q_PROPERTY(bool artwork READ artwork NOTIFY deviceChanged)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY deviceChanged)
    Q_PROPERTY(bool playlistsSupported READ playlistsSupported NOTIFY deviceChanged)
    Q_PROPERTY(IpodModel *ipods READ ipods CONSTANT)
    Q_PROPERTY(QString currentMount READ currentMount NOTIFY deviceChanged)
    Q_PROPERTY(double capacity READ capacity NOTIFY spaceChanged)
    Q_PROPERTY(double freeSpace READ freeSpace NOTIFY spaceChanged)
    Q_PROPERTY(QVariantList usage READ usage NOTIFY spaceChanged)
    Q_PROPERTY(double pendingBytes READ pendingBytes NOTIFY progressChanged)
    Q_PROPERTY(int songCount READ songCount NOTIFY libraryChanged)
    Q_PROPERTY(int albumCount READ albumCount NOTIFY libraryChanged)
    Q_PROPERTY(int audiobookCount READ audiobookCount NOTIFY libraryChanged)
    Q_PROPERTY(int podcastCount READ podcastCount NOTIFY libraryChanged)
    Q_PROPERTY(int videoCount READ videoCount NOTIFY libraryChanged)
    Q_PROPERTY(SongModel *songs READ songs CONSTANT)
    Q_PROPERTY(AlbumModel *albums READ albums CONSTANT)
    Q_PROPERTY(PlaylistModel *playlists READ playlists CONSTANT)
    Q_PROPERTY(QString view READ view NOTIFY viewChanged)
    Q_PROPERTY(QString viewId READ viewId NOTIFY viewChanged)
    Q_PROPERTY(QString viewTitle READ viewTitle NOTIFY viewChanged)
    Q_PROPERTY(QString viewArtist READ viewArtist NOTIFY viewChanged)
    Q_PROPERTY(QString viewArt READ viewArt NOTIFY viewChanged)
    Q_PROPERTY(int viewYear READ viewYear NOTIFY viewChanged)
    Q_PROPERTY(bool viewSeveralArtists READ viewSeveralArtists NOTIFY viewChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool adding READ adding NOTIFY progressChanged)
    Q_PROPERTY(int addDone READ addDone NOTIFY progressChanged)
    Q_PROPERTY(int addTotal READ addTotal NOTIFY progressChanged)
    Q_PROPERTY(QString addCurrent READ addCurrent NOTIFY progressChanged)
    Q_PROPERTY(bool anyAdding READ anyAdding NOTIFY progressChanged)
    Q_PROPERTY(int allAddDone READ allAddDone NOTIFY progressChanged)
    Q_PROPERTY(int allAddTotal READ allAddTotal NOTIFY progressChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY saveStateChanged)
    Q_PROPERTY(bool unsaved READ unsaved NOTIFY saveStateChanged)
    Q_PROPERTY(QString saveError READ saveError NOTIFY saveStateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(QString missingTool READ missingTool CONSTANT)

public:
    explicit Backend(FilePicker *picker, ArtProvider *art, QObject *parent = nullptr);
    ~Backend() override;

    // Where backups and the conversion scratch space go; tests point these
    // into a temporary folder.
    void setFolders(const QString &dataDirectory, const QString &cacheDirectory);
    DeviceWatcher *devices() { return &m_devices; }

    QString state() const;
    QString problem() const;
    QString mounting() const { return m_mounting; }
    QString ejectedName() const;
    QString ipodName() const;
    QString ipodModel() const;
    bool writable() const { return m_current && m_current->mount.writable; }
    bool artwork() const { return m_current && m_current->device.artwork; }
    bool shuffle() const { return m_current && m_current->device.shuffle; }
    bool playlistsSupported() const { return !m_current || m_current->device.playlists; }
    IpodModel *ipods() { return &m_ipodModel; }
    QString currentMount() const { return m_current ? m_current->mount.mountpoint : QString(); }
    double capacity() const { return m_current ? static_cast<double>(m_current->total) : 0; }
    double freeSpace() const { return m_current ? static_cast<double>(m_current->free) : 0; }
    QVariantList usage() const;
    double pendingBytes() const { return m_current ? m_current->pendingBytes : 0; }
    int songCount() const { return m_counts[0]; }
    int albumCount() const { return m_albumCount; }
    int audiobookCount() const { return m_counts[1]; }
    int podcastCount() const { return m_counts[2]; }
    int videoCount() const { return m_counts[3]; }
    SongModel *songs() { return &m_songs; }
    AlbumModel *albums() { return &m_albums; }
    PlaylistModel *playlists() { return &m_playlistModel; }
    QString view() const { return m_view; }
    QString viewId() const { return m_viewId; }
    QString viewTitle() const;
    QString viewArtist() const;
    QString viewArt() const;
    int viewYear() const;
    bool viewSeveralArtists() const;
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bool adding() const { return m_current && m_current->adding(); }
    int addDone() const { return m_current ? m_current->addDone : 0; }
    int addTotal() const { return m_current ? m_current->addTotal : 0; }
    QString addCurrent() const { return m_current ? m_current->addCurrent : QString(); }
    bool anyAdding() const;
    int allAddDone() const;
    int allAddTotal() const;
    bool saving() const { return m_current && m_current->saving; }
    bool unsaved() const { return m_current && m_current->unsaved(); }
    QString saveError() const { return m_current ? m_current->saveError : QString(); }
    bool canUndo() const { return m_current && !m_current->undo.isEmpty(); }
    bool canRedo() const { return m_current && !m_current->redo.isEmpty(); }
    QString missingTool() const { return m_missingTool; }

    // For tests and agents: the shown iPod's playlists and songs as the
    // window has them.
    QVector<Playlist> playlistData() const { return currentPlaylists(); }
    const QHash<quint64, Track> &trackData() const { return currentTracks(); }

    Q_INVOKABLE void showView(const QString &view, const QString &id = {});
    Q_INVOKABLE void addMusic();
    Q_INVOKABLE void addFolder();
    Q_INVOKABLE void addUrls(const QList<QUrl> &urls, const QString &playlistId = {});
    Q_INVOKABLE void addPaths(const QStringList &paths, const QString &playlistId = {});
    // Music dropped on another iPod in the list goes onto that one.
    Q_INVOKABLE void addUrlsToIpod(const QString &mount, const QList<QUrl> &urls);
    // Songs of the shown iPod, copied onto another one.
    Q_INVOKABLE void copyToIpod(const QString &mount, const QStringList &ids);
    Q_INVOKABLE void cancelAdding();
    Q_INVOKABLE void removeFromIpod(const QStringList &ids);
    Q_INVOKABLE QString createPlaylist(const QString &name, const QStringList &ids = {});
    Q_INVOKABLE void renamePlaylist(const QString &id, const QString &name);
    Q_INVOKABLE void deletePlaylist(const QString &id);
    Q_INVOKABLE void addToPlaylist(const QString &id, const QStringList &ids);
    Q_INVOKABLE void removeFromPlaylist(const QString &id, const QVariantList &rows);
    Q_INVOKABLE void moveInPlaylist(const QString &id, const QVariantList &rows, int to);
    Q_INVOKABLE void movePlaylist(int from, int to);
    Q_INVOKABLE QString playlistName(const QString &id) const;
    // An album's songs in track order, for dragging the album onto a playlist.
    Q_INVOKABLE QStringList albumSongIds(const QString &key) const;
    Q_INVOKABLE QString nextPlaylistName() const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void renameIpod(const QString &name);
    // Ejects the iPod shown; another plugged-in one takes its place.
    Q_INVOKABLE void eject();
    Q_INVOKABLE void ejectIpod(const QString &mount);
    Q_INVOKABLE void selectIpod(const QString &mount);
    // The next (or, with -1, the previous) iPod in the list.
    Q_INVOKABLE void nextIpod(int step = 1);
    // Writes what's left and closes every iPod, waiting for them.
    Q_INVOKABLE void finish();

    Q_INVOKABLE QString formatSize(double bytes) const;
    Q_INVOKABLE QString formatLength(double ms) const;
    Q_INVOKABLE QString formatTotal(double ms) const;

signals:
    void stateChanged();
    void deviceChanged();
    void spaceChanged();
    void libraryChanged();
    void viewChanged();
    void queryChanged();
    void progressChanged();
    void saveStateChanged();
    void undoChanged();
    // A short note for the window to show and fade.
    void toast(const QString &message);
    // Songs that just arrived, to be highlighted as they land.
    void arrived(const QStringList &ids);

private:
    struct UndoStep {
        QVector<Playlist> playlists;
    };

    // One plugged-in iPod: its session, on its own thread, and the window's
    // copy of what's on it.
    struct Ipod {
        IpodMount mount;
        int number = 0;  // Names its session and artwork; never reused.
        QString state = QStringLiteral("opening");  // opening, ready, failed, ejecting
        QString problem;
        DeviceInfo device;
        qint64 total = 0;
        qint64 free = 0;
        QThread *thread = nullptr;
        QPointer<Session> session;

        QHash<quint64, Track> tracks;
        QHash<quint64, QString> searchText;
        QVector<Playlist> playlists;
        QVector<UndoStep> undo;
        QVector<UndoStep> redo;
        int generation = 0;
        int savedGeneration = 0;
        bool tracksUnsaved = false;
        bool saving = false;
        bool pushPending = false;
        QString saveError;

        QHash<int, quint64> jobPlaylist;
        QHash<QString, double> estimates;
        double pendingBytes = 0;
        int addDone = 0;
        int addTotal = 0;
        QString addCurrent;

        // Where the window was on this iPod, for coming back to it.
        QString view = QStringLiteral("songs");
        QString viewId;

        QString name() const;
        bool unsaved() const { return generation != savedGeneration || tracksUnsaved; }
        bool adding() const { return addTotal > 0; }
        QString artPrefix() const { return QString::number(number) + QLatin1Char('-'); }
    };

    void devicesChanged();
    void deviceEjected(const QString &mountpoint, const QString &error);
    Ipod *find(const QString &mountpoint) const;
    Ipod *byNumber(int number) const;
    Ipod *sessionIpod(int number, const Session *session) const;
    void removeIpod(Ipod *ipod);
    Ipod *nextShown(const Ipod *leaving) const;
    void setCurrent(Ipod *ipod);
    void openSession(Ipod *ipod);
    void closeSession(Ipod *ipod, bool wait, bool reportFailure, const std::function<void()> &whenClosed = {});
    void updateIpodList();
    bool canAddTo(const Ipod *ipod);
    void addPathsTo(Ipod *ipod, const QStringList &paths, const QString &playlistId);
    void startCopy(int number, const QVector<CopySource> &sources);
    void editPlaylists(const std::function<void(QVector<Playlist> &)> &change);
    void playlistsEdited();
    void pushPlaylists();
    void scheduleRefresh();
    void refreshNow();
    const QHash<quint64, Track> &currentTracks() const { return m_current ? m_current->tracks : m_noTracks; }
    const QVector<Playlist> &currentPlaylists() const { return m_current ? m_current->playlists : m_noPlaylists; }
    QVector<quint64> viewRows() const;
    QVector<Album> albumList() const;
    bool matches(const Track &track) const;
    static void indexTrack(Ipod *ipod, const Track &track);
    Playlist *findPlaylist(quint64 id);
    void addFinished(Ipod *ipod, const QString &source);
    static QString modelText(const DeviceInfo &device);

    FilePicker *m_picker;
    ArtProvider *m_art;
    DeviceWatcher m_devices;
    QString m_dataDirectory;
    QString m_cacheDirectory;
    QString m_missingTool;

    // With no iPod shown: waiting for one, or the last one just ejected.
    QString m_state = QStringLiteral("waiting");
    QString m_problem;
    QString m_mounting;
    QString m_ejectedName;

    std::vector<std::unique_ptr<Ipod>> m_ipods;
    Ipod *m_current = nullptr;
    int m_nextNumber = 0;
    QString m_pickTarget;
    IpodModel m_ipodModel;

    const QHash<quint64, Track> m_noTracks;
    const QVector<Playlist> m_noPlaylists;
    int m_counts[4] = {0, 0, 0, 0};
    int m_albumCount = 0;
    qint64 m_bytes[4] = {0, 0, 0, 0};

    SongModel m_songs;
    AlbumModel m_albums;
    PlaylistModel m_playlistModel;
    QString m_view = QStringLiteral("songs");
    QString m_viewId;
    QString m_query;
    QTimer m_refresh;
    QTimer m_push;

    int m_nextJob = 0;
    QStringList m_arrived;
    QTimer m_arrivedTimer;
};
