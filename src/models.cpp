#include "models.h"

// ---- songs

SongModel::SongModel(const QHash<quint64, Track> *store, QObject *parent)
    : KeyedListModel<SongRowKey>(parent), m_store(store)
{
}

QHash<int, QByteArray> SongModel::roleNames() const
{
    return {
        {IdRole, "songId"},   {TitleRole, "title"},   {ArtistRole, "artist"},   {AlbumRole, "album"},
        {GenreRole, "genre"}, {YearRole, "year"},     {TrackRole, "trackNumber"}, {LengthRole, "length"},
        {PlaysRole, "plays"}, {ArtRole, "art"},       {SelectedRole, "selected"}, {KindRole, "kind"},
    };
}

QVariant SongModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_keys.size())
        return {};
    const SongRowKey key = m_keys[index.row()];
    const auto it = m_store->constFind(key.first);
    if (it == m_store->constEnd())
        return {};
    const Track &t = it.value();
    switch (role) {
    case IdRole:
        return QString::number(t.dbid);
    case TitleRole:
        return t.title;
    case ArtistRole:
        return t.artist;
    case AlbumRole:
        return t.album;
    case GenreRole:
        return t.genre;
    case YearRole:
        return t.year;
    case TrackRole:
        return t.trackNumber;
    case LengthRole:
        return t.lengthMs;
    case PlaysRole:
        return t.plays;
    case ArtRole:
        return t.hasArtwork ? QString::number(t.dbid) : QString();
    case SelectedRole:
        return m_selected.contains(key);
    case KindRole:
        return t.isAudiobook() ? QStringLiteral("audiobook")
               : t.isPodcast() ? QStringLiteral("podcast")
               : t.isVideo()   ? QStringLiteral("video")
                               : QStringLiteral("music");
    }
    return {};
}

double SongModel::totalLength() const
{
    double total = 0;
    for (const SongRowKey &key : m_keys)
        total += m_store->value(key.first).lengthMs;
    return total;
}

double SongModel::totalSize() const
{
    double total = 0;
    for (const SongRowKey &key : m_keys)
        total += static_cast<double>(m_store->value(key.first).size);
    return total;
}

void SongModel::setRows(const QVector<quint64> &rows)
{
    QVector<SongRowKey> keys;
    keys.reserve(rows.size());
    QHash<quint64, int> seen;
    for (const quint64 dbid : rows)
        keys.append({dbid, seen[dbid]++});
    const int before = m_keys.size();
    const QVector<SongRowKey> oldKeys = m_keys;
    setKeys(keys);

    // A selection never outlives its rows.
    QSet<SongRowKey> kept;
    const QSet<SongRowKey> present(m_keys.begin(), m_keys.end());
    for (const SongRowKey &key : std::as_const(m_selected))
        if (present.contains(key))
            kept.insert(key);
    const SongRowKey cursorKey = m_cursor >= 0 && m_cursor < oldKeys.size() ? oldKeys[m_cursor] : SongRowKey{0, -1};
    const int cursor = m_keys.indexOf(cursorKey);
    if (kept != m_selected || cursor != m_cursor) {
        m_selected = kept;
        m_cursor = cursor;
        if (m_anchor >= m_keys.size())
            m_anchor = -1;
        emit selectionChanged();
    }
    if (before != m_keys.size() || oldKeys != m_keys)
        emit countChanged();
}

void SongModel::setSelection(const QSet<SongRowKey> &selected)
{
    QSet<SongRowKey> changed = selected;
    changed.unite(m_selected);
    for (const SongRowKey &key : selected)
        if (m_selected.contains(key))
            changed.remove(key);
    m_selected = selected;
    if (changed.size() > 64) {
        if (!m_keys.isEmpty())
            emit dataChanged(index(0), index(m_keys.size() - 1), {SelectedRole});
    } else {
        for (const SongRowKey &key : std::as_const(changed)) {
            const int row = m_keys.indexOf(key);
            if (row >= 0)
                emit dataChanged(index(row), index(row), {SelectedRole});
        }
    }
    emit selectionChanged();
}

void SongModel::click(int row, int modifiers)
{
    if (row < 0 || row >= m_keys.size())
        return;
    QSet<SongRowKey> next;
    if (modifiers & Qt::ShiftModifier && m_anchor >= 0 && m_anchor < m_keys.size()) {
        if (modifiers & Qt::ControlModifier)
            next = m_selected;
        for (int i = qMin(m_anchor, row); i <= qMax(m_anchor, row); ++i)
            next.insert(m_keys[i]);
    } else if (modifiers & Qt::ControlModifier) {
        next = m_selected;
        if (next.contains(m_keys[row]))
            next.remove(m_keys[row]);
        else
            next.insert(m_keys[row]);
        m_anchor = row;
    } else {
        next.insert(m_keys[row]);
        m_anchor = row;
    }
    m_cursor = row;
    setSelection(next);
}

void SongModel::pressForDrag(int row)
{
    if (row < 0 || row >= m_keys.size() || m_selected.contains(m_keys[row]))
        return;
    click(row, 0);
}

void SongModel::moveCursor(int delta, bool extend)
{
    if (m_keys.isEmpty())
        return;
    const int row = qBound(0, (m_cursor < 0 ? (delta > 0 ? -1 : m_keys.size()) : m_cursor) + delta, m_keys.size() - 1);
    click(row, extend ? int(Qt::ShiftModifier) : 0);
}

void SongModel::selectAll()
{
    const QSet<SongRowKey> all(m_keys.begin(), m_keys.end());
    setSelection(all);
}

void SongModel::clearSelection()
{
    if (m_selected.isEmpty())
        return;
    setSelection({});
}

void SongModel::selectRows(const QVariantList &rows)
{
    QSet<SongRowKey> next;
    for (const QVariant &row : rows) {
        const int r = row.toInt();
        if (r >= 0 && r < m_keys.size())
            next.insert(m_keys[r]);
    }
    setSelection(next);
}

bool SongModel::isSelected(int row) const
{
    return row >= 0 && row < m_keys.size() && m_selected.contains(m_keys[row]);
}

QStringList SongModel::selectedIds() const
{
    QStringList out;
    QSet<quint64> seen;
    for (const SongRowKey &key : m_keys) {
        if (m_selected.contains(key) && !seen.contains(key.first)) {
            seen.insert(key.first);
            out.append(QString::number(key.first));
        }
    }
    return out;
}

QVariantList SongModel::selectedRows() const
{
    QVariantList out;
    for (int row = 0; row < m_keys.size(); ++row)
        if (m_selected.contains(m_keys[row]))
            out.append(row);
    return out;
}

QString SongModel::idAt(int row) const
{
    return row >= 0 && row < m_keys.size() ? QString::number(m_keys[row].first) : QString();
}

// ---- albums

QHash<int, QByteArray> AlbumModel::roleNames() const
{
    return {{KeyRole, "albumKey"}, {TitleRole, "title"},   {ArtistRole, "artist"}, {YearRole, "year"},
            {CountRole, "songs"},  {LengthRole, "length"}, {ArtRole, "art"}};
}

QVariant AlbumModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_keys.size())
        return {};
    const Album album = m_albums.value(m_keys[index.row()]);
    switch (role) {
    case KeyRole:
        return album.key;
    case TitleRole:
        return album.title;
    case ArtistRole:
        return album.artist;
    case YearRole:
        return album.year;
    case CountRole:
        return album.count;
    case LengthRole:
        return static_cast<double>(album.lengthMs);
    case ArtRole:
        return album.art ? QString::number(album.art) : QString();
    }
    return {};
}

void AlbumModel::setAlbums(const QVector<Album> &albums)
{
    QHash<QString, Album> byKey;
    QVector<QString> keys;
    keys.reserve(albums.size());
    for (const Album &album : albums) {
        byKey.insert(album.key, album);
        keys.append(album.key);
    }
    const int before = m_keys.size();
    m_albums = byKey;
    setKeys(keys);
    touchAll();
    if (before != m_keys.size())
        emit countChanged();
}

// ---- playlists

PlaylistModel::PlaylistModel(const QVector<Playlist> *playlists, const QHash<quint64, Track> *store, QObject *parent)
    : KeyedListModel<quint64>(parent), m_playlists(playlists), m_store(store)
{
}

QHash<int, QByteArray> PlaylistModel::roleNames() const
{
    return {{IdRole, "playlistId"}, {NameRole, "name"}, {CountRole, "songs"}, {LengthRole, "length"}};
}

QVariant PlaylistModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_keys.size())
        return {};
    const quint64 id = m_keys[index.row()];
    for (const Playlist &playlist : *m_playlists) {
        if (playlist.id != id)
            continue;
        switch (role) {
        case IdRole:
            return QString::number(playlist.id);
        case NameRole:
            return playlist.name;
        case CountRole:
            return playlist.tracks.size();
        case LengthRole: {
            double total = 0;
            for (const quint64 dbid : playlist.tracks)
                total += m_store->value(dbid).lengthMs;
            return total;
        }
        }
    }
    return {};
}

void PlaylistModel::sync()
{
    QVector<quint64> ids;
    for (const Playlist &playlist : *m_playlists)
        ids.append(playlist.id);
    const int before = m_keys.size();
    setKeys(ids);
    touchAll();
    if (before != m_keys.size())
        emit countChanged();
}

int PlaylistModel::rowOf(const QString &id) const
{
    return m_keys.indexOf(id.toULongLong());
}
