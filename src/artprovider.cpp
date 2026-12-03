#include "artprovider.h"

#include "session.h"

#include <QMetaObject>
#include <QPainter>
#include <QPainterPath>
#include <QUrlQuery>

namespace {
// A cover as the window shows it: filling a square of the size asked for,
// cropped rather than squeezed, with its corners rounded here so no shader
// is needed to do it. Roundness is the corner radius over the width.
QImage shaped(const QImage &image, QSize size, double roundness)
{
    if (image.isNull())
        return image;
    if (!size.isValid() || size.isEmpty())
        size = image.size();
    const QImage scaled = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QImage cropped = scaled.copy((scaled.width() - size.width()) / 2, (scaled.height() - size.height()) / 2,
                                       size.width(), size.height());
    if (roundness <= 0)
        return cropped;
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    const double radius = qMin(roundness * size.width(), size.width() / 2.0);
    QPainterPath path;
    path.addRoundedRect(QRectF(QPointF(0, 0), QSizeF(size)), radius, radius);
    painter.fillPath(path, QBrush(cropped));
    return out;
}
}

class ArtResponse : public QQuickImageResponse {
public:
    ArtResponse(const QSize &size, double roundness) : m_size(size), m_roundness(roundness) {}

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    // Called once, by whoever took the response out of the pending set: the
    // engine deletes a response once it has finished.
    void finish(const QImage &image)
    {
        m_image = shaped(image, m_size, m_roundness);
        emit finished();
    }

private:
    QSize m_size;
    double m_roundness = 0;
    QImage m_image;
};

ArtProvider::ArtProvider()
{
    // Covers are small; a few hundred of them is a few dozen megabytes.
    m_cache.setMaxCost(64 * 1024);
}

void ArtProvider::setSession(int ipod, Session *session)
{
    QList<ArtResponse *> orphans;
    {
        QMutexLocker lock(&m_mutex);
        if (session) {
            m_sessions.insert(ipod, session);
            return;
        }
        m_sessions.remove(ipod);
        const QString prefix = QStringLiteral("%1-").arg(ipod);
        for (const QString &key : m_cache.keys())
            if (key.startsWith(prefix))
                m_cache.remove(key);
        for (auto it = m_pending.begin(); it != m_pending.end();) {
            if (it.value() == ipod) {
                orphans.append(it.key());
                it = m_pending.erase(it);
            } else {
                ++it;
            }
        }
    }
    // Requests a closed iPod will never answer are answered empty.
    for (ArtResponse *response : std::as_const(orphans))
        response->finish({});
}

QQuickImageResponse *ArtProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    // "<iPod>-<song id>?r=<roundness>"; the picture is cached by song,
    // whatever the corners.
    const QString key = id.section('?', 0, 0);
    const double roundness = QUrlQuery(id.section('?', 1)).queryItemValue("r").toDouble();
    const int ipod = key.section('-', 0, 0).toInt();
    const quint64 dbid = key.section('-', 1).toULongLong();
    auto *response = new ArtResponse(requestedSize, roundness);
    QPointer<Session> session;
    {
        QMutexLocker lock(&m_mutex);
        if (QImage *cached = m_cache.object(key)) {
            const QImage image = *cached;
            lock.unlock();
            response->finish(image);
            return response;
        }
        session = m_sessions.value(ipod);
        if (session)
            m_pending.insert(response, ipod);
    }
    if (!session) {
        response->finish({});
        return response;
    }
    QMetaObject::invokeMethod(
        session.data(),
        [this, session, response, dbid, key] {
            if (!session)
                return;
            const QImage image = session->artwork(dbid);
            {
                QMutexLocker lock(&m_mutex);
                // Whoever takes it out of the pending set answers it.
                if (!m_pending.remove(response))
                    return;
                m_cache.insert(key, new QImage(image), qMax<qsizetype>(1, image.sizeInBytes() / 1024));
            }
            response->finish(image);
        },
        Qt::QueuedConnection);
    return response;
}
