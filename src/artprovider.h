#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QHash>

class Session;
class ArtResponse;

// Album art from the iPods, as image://art/<iPod>-<song id>, where <iPod> is
// the number the window gave the open iPod. The pictures live in each iPod's
// ArtworkDB, which only its session's thread may read, so each request is
// handed to it and answered when it has looked.
class ArtProvider : public QQuickAsyncImageProvider {
public:
    ArtProvider();

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // Called from the window's thread as iPods open and close; null forgets
    // one.
    void setSession(int ipod, Session *session);

private:
    QMutex m_mutex;
    QHash<int, QPointer<Session>> m_sessions;
    QCache<QString, QImage> m_cache;
    QHash<ArtResponse *, int> m_pending;
};
