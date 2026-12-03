#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QVector>
#include <algorithm>

#include "track.h"

// A list model over keys, updated by handing it the whole new list. It works
// out what was removed, added and moved, and tells the view in those terms,
// so lists animate and keep their scroll position instead of being reset.
template <typename Key>
class KeyedListModel : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_keys.size(); }
    const QVector<Key> &keys() const { return m_keys; }

    void setKeys(const QVector<Key> &next)
    {
        if (next == m_keys)
            return;
        QHash<Key, int> wanted;
        wanted.reserve(next.size());
        for (int i = 0; i < next.size(); ++i)
            wanted.insert(next[i], i);

        // The rows that can stay are the longest run already in the new order;
        // everything else is taken out and put back where it goes.
        QVector<int> order;
        QVector<int> rowsInOrder;
        for (int row = 0; row < m_keys.size(); ++row) {
            const auto it = wanted.constFind(m_keys[row]);
            if (it != wanted.constEnd()) {
                order.append(it.value());
                rowsInOrder.append(row);
            }
        }
        const QVector<int> stayIndexes = longestIncreasing(order);
        if (m_keys.size() > 40 && stayIndexes.size() < m_keys.size() / 3) {
            beginResetModel();
            m_keys = next;
            endResetModel();
            return;
        }
        QSet<Key> stay;
        for (const int i : stayIndexes)
            stay.insert(m_keys[rowsInOrder[i]]);

        for (int row = m_keys.size() - 1; row >= 0;) {
            if (stay.contains(m_keys[row])) {
                --row;
                continue;
            }
            int first = row;
            while (first > 0 && !stay.contains(m_keys[first - 1]))
                --first;
            beginRemoveRows({}, first, row);
            m_keys.remove(first, row - first + 1);
            endRemoveRows();
            row = first - 1;
        }
        for (int i = 0; i < next.size();) {
            if (i < m_keys.size() && m_keys[i] == next[i]) {
                ++i;
                continue;
            }
            int last = i;
            while (last + 1 < next.size() && !stay.contains(next[last + 1]))
                ++last;
            beginInsertRows({}, i, last);
            for (int k = i; k <= last; ++k)
                m_keys.insert(k, next[k]);
            endInsertRows();
            i = last + 1;
        }
    }

    // Another list altogether (another iPod's): no animating from the old one.
    void resetKeys(const QVector<Key> &next)
    {
        beginResetModel();
        m_keys = next;
        endResetModel();
    }

    // Every row's data may have changed (a rename, a count).
    void touchAll()
    {
        if (!m_keys.isEmpty())
            emit dataChanged(index(0), index(m_keys.size() - 1));
    }

protected:
    static QVector<int> longestIncreasing(const QVector<int> &values)
    {
        // Patience sorting, with back links to recover the run.
        QVector<int> tails, tailIndex, previous(values.size(), -1);
        for (int i = 0; i < values.size(); ++i) {
            const int at = int(std::lower_bound(tails.begin(), tails.end(), values[i]) - tails.begin());
            if (at == tails.size()) {
                tails.append(values[i]);
                tailIndex.append(i);
            } else {
                tails[at] = values[i];
                tailIndex[at] = i;
            }
            previous[i] = at > 0 ? tailIndex[at - 1] : -1;
        }
        QVector<int> run;
        for (int i = tailIndex.isEmpty() ? -1 : tailIndex.last(); i >= 0; i = previous[i])
            run.prepend(i);
        return run;
    }

    QVector<Key> m_keys;
};

// A row: the song, and which time it appears (a playlist can hold a song
// twice).
using SongRowKey = QPair<quint64, int>;

// The songs in whatever the window shows: all songs, an album, a playlist, a
// search. Selection lives here rather than in the delegates, so it survives
// scrolling.
class SongModel : public KeyedListModel<SongRowKey> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(int cursor READ cursor NOTIFY selectionChanged)
    Q_PROPERTY(double totalLength READ totalLength NOTIFY countChanged)
    Q_PROPERTY(double totalSize READ totalSize NOTIFY countChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistRole,
        AlbumRole,
        GenreRole,
        YearRole,
        TrackRole,
        LengthRole,
        PlaysRole,
        ArtRole,
        SelectedRole,
        KindRole,
    };

    explicit SongModel(const QHash<quint64, Track> *store, QObject *parent = nullptr);
    // Points the list at another iPod's songs, emptied until it's given rows.
    void setStore(const QHash<quint64, Track> *store, const QString &artPrefix);

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_keys.size(); }
    int selectedCount() const { return m_selected.size(); }
    int cursor() const { return m_cursor; }
    double totalLength() const;
    double totalSize() const;

    void setRows(const QVector<quint64> &rows);
    void refresh() { touchAll(); }

    // A click: plain picks one, Ctrl toggles, Shift extends from the anchor.
    Q_INVOKABLE void click(int row, int modifiers);
    // Keeps a selection that's being dragged; picks the row otherwise.
    Q_INVOKABLE void pressForDrag(int row);
    Q_INVOKABLE void moveCursor(int delta, bool extend);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void selectRows(const QVariantList &rows);
    Q_INVOKABLE bool isSelected(int row) const;
    Q_INVOKABLE QStringList selectedIds() const;
    Q_INVOKABLE QVariantList selectedRows() const;
    Q_INVOKABLE QString idAt(int row) const;

signals:
    void countChanged();
    void selectionChanged();

private:
    void setSelection(const QSet<SongRowKey> &selected);

    const QHash<quint64, Track> *m_store;
    QString m_artPrefix;
    QSet<SongRowKey> m_selected;
    int m_anchor = -1;
    int m_cursor = -1;
};

// Which album each song is in. Songs marked as part of a compilation go
// together under the album's name, as iTunes has them; songs with an album
// artist go with the rest of that artist's album. Songs with neither join the
// album of that name their track numbers fit into, as the songs of a
// soundtrack never marked as one do; otherwise each artist's songs are an
// album of their own.
struct AlbumGroups {
    QHash<quint64, QString> keys;    // a song's dbid → its album's key
    QHash<QString, QString> artists; // an album's key → the artist it's shown under
    QString keyOf(const Track &t) const { return keys.value(t.dbid); }
};
AlbumGroups groupAlbums(const QHash<quint64, Track> &tracks);

struct Album {
    QString key;
    QString title;
    QString artist;
    int year = 0;
    int count = 0;
    qint64 lengthMs = 0;
    quint64 art = 0;
    bool severalArtists = false;  // its songs aren't all by one artist
};

class AlbumModel : public KeyedListModel<QString> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { KeyRole = Qt::UserRole + 1, TitleRole, ArtistRole, YearRole, CountRole, LengthRole, ArtRole };

    using KeyedListModel::KeyedListModel;

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_keys.size(); }

    void setAlbums(const QVector<Album> &albums);
    Album album(const QString &key) const { return m_albums.value(key); }
    // Another iPod's albums are on their way: the shelf starts again.
    void clear(const QString &artPrefix);
    QString artPrefix() const { return m_artPrefix; }

signals:
    void countChanged();

private:
    QHash<QString, Album> m_albums;
    QString m_artPrefix;
};

class PlaylistModel : public KeyedListModel<quint64> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, CountRole, LengthRole };

    PlaylistModel(const QVector<Playlist> *playlists, const QHash<quint64, Track> *store, QObject *parent = nullptr);
    void setSource(const QVector<Playlist> *playlists, const QHash<quint64, Track> *store);

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_keys.size(); }

    void sync();
    Q_INVOKABLE int rowOf(const QString &id) const;

signals:
    void countChanged();

private:
    const QVector<Playlist> *m_playlists;
    const QHash<quint64, Track> *m_store;
};

// One plugged-in iPod, as the list of them shows it.
struct IpodRow {
    QString mount;
    QString name;
    QString model;
    QString state;  // opening, ready, failed, ejecting
    QString problem;
    bool current = false;
    bool writable = true;
    bool shuffle = false;
    bool playlists = true;
    int addDone = 0;
    int addTotal = 0;
    bool saving = false;
    bool unsaved = false;
    double capacity = 0;
    double free = 0;
};

// Every iPod plugged in, in the order they came: the window shows one at a
// time, and the others take songs dropped on them.
class IpodModel : public KeyedListModel<QString> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        MountRole = Qt::UserRole + 1,
        NameRole,
        ModelRole,
        StateRole,
        ProblemRole,
        CurrentRole,
        WritableRole,
        ShuffleRole,
        PlaylistsRole,
        AddDoneRole,
        AddTotalRole,
        SavingRole,
        UnsavedRole,
        CapacityRole,
        FreeRole,
    };

    using KeyedListModel::KeyedListModel;

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_keys.size(); }

    void setIpods(const QVector<IpodRow> &rows);
    Q_INVOKABLE int rowOf(const QString &mount) const { return m_keys.indexOf(mount); }

signals:
    void countChanged();

private:
    QHash<QString, IpodRow> m_rows;
};
