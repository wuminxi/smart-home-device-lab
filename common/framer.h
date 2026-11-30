#pragma once

#include <QByteArray>
#include <QList>

namespace sh {

// 以 '\n' 分隔的 JSON 行协议分帧器。
// QTcpSocket 可能一次 readyRead 给出半条报文，也可能给出多条，必须自己攒帧。
class LineFramer
{
public:
    void append(const QByteArray& data);
    QList<QByteArray> takeFrames();
    void clear();
    int pendingBytes() const { return m_buf.size(); }

    static constexpr int kMaxPendingBytes = 8192;

private:
    QByteArray m_buf;
};

} // namespace sh
