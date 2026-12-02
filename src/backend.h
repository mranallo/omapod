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

#include "devices.h"
#include "models.h"
#include "track.h"

class ArtProvider;
class FilePicker;
class Session;

// What the window shows and does: the plugged-in iPod, its songs, albums and
// playlists, and the actions on them. The iPod's database itself is the
// session's, on its own thread; this keeps a copy to show, and is where
// playlists are edited (and undone), so editing never waits on the iPod.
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
    Q_PROPERTY(QVariantList ipods READ ipods NOTIFY ipodsChanged)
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
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool adding READ adding NOTIFY progressChanged)
    Q_PROPERTY(int addDone READ addDone NOTIFY progressChanged)
    Q_PROPERTY(int addTotal READ addTotal NOTIFY progressChanged)
    Q_PROPERTY(QString addCurrent READ addCurrent NOTIFY progressChanged)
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

    QString state() const { return m_state; }
    QString problem() const { return m_problem; }
    QString mounting() const { return m_mounting; }
    QString ejectedName() const { return m_ejectedName; }
    QString ipodName() const { return m_device.name.isEmpty() ? QStringLiteral("iPod") : m_device.name; }
    QString ipodModel() const;
    bool writable() const { return m_mount.writable; }
    bool artwork() const { return m_device.artwork; }
    QVariantList ipods() const;
    QString currentMount() const { return m_mount.mountpoint; }
    double capacity() const { return static_cast<double>(m_total); }
    double freeSpace() const { return static_cast<double>(m_free); }
    QVariantList usage() const;
    double pendingBytes() const { return m_pendingBytes; }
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
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bool adding() const { return m_addTotal > 0; }
    int addDone() const { return m_addDone; }
    int addTotal() const { return m_addTotal; }
    QString addCurrent() const { return m_addCurrent; }
    bool saving() const { return m_saving; }
    bool unsaved() const { return m_generation != m_savedGeneration || m_tracksUnsaved; }
    QString saveError() const { return m_saveError; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString missingTool() const { return m_missingTool; }

    // For tests and agents: the playlists as the window has them.
    QVector<Playlist> playlistData() const { return m_playlists; }
    const QHash<quint64, Track> &trackData() const { return m_tracks; }

    Q_INVOKABLE void showView(const QString &view, const QString &id = {});
    Q_INVOKABLE void addMusic();
    Q_INVOKABLE void addFolder();
    Q_INVOKABLE void addUrls(const QList<QUrl> &urls, const QString &playlistId = {});
    Q_INVOKABLE void addPaths(const QStringList &paths, const QString &playlistId = {});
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
    Q_INVOKABLE void eject();
    Q_INVOKABLE void selectIpod(const QString &mountpoint);
    // Writes what's left and closes the iPod, waiting for it.
    Q_INVOKABLE void finish();

    Q_INVOKABLE QString formatSize(double bytes) const;
    Q_INVOKABLE QString formatLength(double ms) const;
    Q_INVOKABLE QString formatTotal(double ms) const;

signals:
    void stateChanged();
    void deviceChanged();
    void ipodsChanged();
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
    void devicesChanged();
    void openSession(const IpodMount &mount);
    void closeSession(bool wait, bool reportFailure);
    void setState(const QString &state, const QString &problem = {});
    void editPlaylists(const std::function<void(QVector<Playlist> &)> &change);
    void playlistsEdited();
    void pushPlaylists();
    void scheduleRefresh();
    void refreshNow();
    QVector<quint64> viewRows() const;
    QVector<Album> albumList() const;
    bool matches(const Track &track) const;
    void indexTrack(const Track &track);
    Playlist *findPlaylist(quint64 id);
    void addFinished(int job, const QString &source);

    FilePicker *m_picker;
    ArtProvider *m_art;
    DeviceWatcher m_devices;
    QString m_dataDirectory;
    QString m_cacheDirectory;
    QString m_missingTool;

    QString m_state = QStringLiteral("waiting");
    QString m_problem;
    QString m_mounting;
    QString m_ejectedName;
    IpodMount m_mount;
    QString m_chosenMount;
    DeviceInfo m_device;
    qint64 m_total = 0;
    qint64 m_free = 0;
    QThread *m_thread = nullptr;
    QPointer<Session> m_session;

    QHash<quint64, Track> m_tracks;
    QHash<quint64, QString> m_searchText;
    QVector<Playlist> m_playlists;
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

    struct UndoStep {
        QVector<Playlist> playlists;
    };
    QVector<UndoStep> m_undo;
    QVector<UndoStep> m_redo;
    int m_generation = 0;
    int m_savedGeneration = 0;
    bool m_tracksUnsaved = false;
    bool m_saving = false;
    QString m_saveError;
    QTimer m_push;

    int m_nextJob = 0;
    QHash<int, quint64> m_jobPlaylist;
    QHash<QString, double> m_estimates;
    double m_pendingBytes = 0;
    int m_addDone = 0;
    int m_addTotal = 0;
    QString m_addCurrent;
    QStringList m_arrived;
    QTimer m_arrivedTimer;
};
