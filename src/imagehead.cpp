#include "imagehead.h"
#include "config.h"
#include <archive.h>
#include <archive_entry.h>
#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <cstring>

const qint64 kMaxHeadSize = 512 * 1024 * 1024LL;

qint64 firstPartitionEnd(const char *buf, qint64 len)
{
    auto u32 = [buf](qint64 off) { quint32 v; memcpy(&v, buf + off, 4); return (qint64)v; };
    auto u64 = [buf](qint64 off) { quint64 v; memcpy(&v, buf + off, 8); return (qint64)v; };

    if (len >= 1024 && !memcmp(buf + 512, "EFI PART", 8)) {
        const qint64 entries = u64(512 + 72) * 512;
        if (entries < 1024 || entries + 128 > len)
            return -1;
        const qint64 lastLba = u64(entries + 40);
        return lastLba > 0 ? (lastLba + 1) * 512 : -1;
    }

    if (len >= 512 && (quint8)buf[510] == 0x55 && (quint8)buf[511] == 0xAA) {
        const qint64 start = u32(446 + 8), count = u32(446 + 12);
        return start && count ? (start + count) * 512 : -1;
    }
    return -1;
}

/*
 * Decompress the start of a compressed image, up to the end of its boot
 * partition, into headPath: enough to read the boot binaries from. That is
 * 129 MiB of a Gemstone image, a few seconds' work, where the whole image
 * would be gigabytes. Returns false if it is not a compressed disk image.
 */
bool extractImageHead(const QString &imagePath, const QString &headPath, const std::function<bool()> &isCancelled)
{
    struct archive *a = archive_read_new();
    struct archive_entry *entry;
    /* the formats DownloadExtractThread writes images from */
    archive_read_support_filter_all(a);
    archive_read_support_format_zip(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_raw(a);

    QFile out(headPath);
    bool ok = false;
#ifdef Q_OS_WIN
    /* The 8-bit API takes the ANSI code page, which cannot hold every path */
    const std::wstring fn = QDir::toNativeSeparators(imagePath).toStdWString();
    if (archive_read_open_filename_w(a, fn.c_str(), 1024 * 1024) == ARCHIVE_OK
#else
    const QByteArray fn = QFile::encodeName(imagePath);
    if (archive_read_open_filename(a, fn.constData(), 1024 * 1024) == ARCHIVE_OK
#endif
        && archive_read_next_header(a, &entry) == ARCHIVE_OK
        && out.open(QIODevice::WriteOnly)) {
        QByteArray buf(IMAGEWRITER_BLOCKSIZE, Qt::Uninitialized);
        /* The partition table, MBR or GPT with its entries, is in here */
        QByteArray start;
        const qint64 tableSize = 64 * 1024;
        qint64 written = 0, headEnd = 0;
        while (!(isCancelled && isCancelled())) {
            const la_ssize_t n = archive_read_data(a, buf.data(), buf.size());
            if (n <= 0)
                break;
            if (out.write(buf.constData(), n) != n)
                break;
            written += n;
            if (!headEnd && start.size() < tableSize)
                start += buf.left(qMin<qint64>(n, tableSize - start.size()));
            if (!headEnd && start.size() >= tableSize) {
                const qint64 partEnd = firstPartitionEnd(start.constData(), start.size());
                if (partEnd <= 0 || partEnd > kMaxHeadSize)
                    break;
                /* DeviceWrapper reads whole 4 KiB blocks, possibly one past the end */
                headEnd = ((partEnd + 4095) & ~4095LL) + 4096;
            }
            if (headEnd && written >= headEnd) {
                ok = true;
                break;
            }
        }
    }
    out.close();
    archive_read_free(a);
    return ok;
}

/*
 * In this order:
 * 1. The file as it is. Anything but NotGemstone is the answer.
 * 2. NotGemstone with a partition table at the start of the file: an
 *    uncompressed disk image whose partition 1 is not a Gemstone boot
 *    partition (or not FAT). That is the answer too.
 * 3. No partition table: it may be compressed. Decompress its head into a
 *    temporary file in CacheLocation and inspect that. If it does not
 *    decompress into a disk image, the answer from step 1 stands.
 */
BootPartitionInspection inspectLocalImage(const QString &imagePath, const std::function<bool()> &isCancelled)
{
    const BootPartitionInspection raw = inspectBootPartition(imagePath);
    if (raw.support != CustomizationSupport::NotGemstone)
        return raw;

    QFile f(imagePath);
    if (!f.open(QIODevice::ReadOnly))
        return raw;
    const QByteArray start = f.read(64 * 1024);
    f.close();
    if (firstPartitionEnd(start.constData(), start.size()) > 0)
        return raw;

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    /* The name DfuThread::removeLeftoverTempFiles() cleans up after a crash */
    QTemporaryFile head(dir + QDir::separator() + "dfu_head_XXXXXX");
    if (!head.open()) {
        qDebug() << "Cannot inspect the compressed image: no temporary file:" << head.errorString();
        return raw;
    }
    head.close();
    if (!extractImageHead(imagePath, head.fileName(), isCancelled))
        return raw;
    return inspectBootPartition(head.fileName());
}
