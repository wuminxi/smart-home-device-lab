#include "common/framer.h"

namespace sh {

void LineFramer::append(const QByteArray& data)
{
    m_buf.append(data);
    // 单帧超过上限说明对端不守协议（没有换行/发了垃圾），丢弃防止内存被撑爆。
    if (m_buf.size() > kMaxPendingBytes && !m_buf.contains('\n'))
        m_buf.clear();
}

QList<QByteArray> LineFramer::takeFrames()
{
    QList<QByteArray> frames;
    int idx = m_buf.indexOf('\n');
    while (idx >= 0) {
        QByteArray one = m_buf.left(idx).trimmed();
        m_buf.remove(0, idx + 1);
        if (!one.isEmpty())
            frames.append(one);
        idx = m_buf.indexOf('\n');
    }
    return frames;
}

void LineFramer::clear()
{
    m_buf.clear();
}

} // namespace sh
