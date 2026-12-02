#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QSet>

class Session;
class ArtResponse;

// Album art from the iPod, as image://art/<song id>. The pictures live in the
// iPod's ArtworkDB, which only the session's thread may read, so each request
// is handed to it and answered when it has looked.
class ArtProvider : public QQuickAsyncImageProvider {
public:
    ArtProvider();

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // Called from the window's thread when the open iPod changes.
    void setSession(Session *session);

private:
    QMutex m_mutex;
    QPointer<Session> m_session;
    QCache<QString, QImage> m_cache;
    QSet<ArtResponse *> m_pending;
};
