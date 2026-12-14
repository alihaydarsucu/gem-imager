/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include <QtTest>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <archive.h>
#include <archive_entry.h>
#include "bootpartition.h"
#include "imagehead.h"
#include "fatimage.h"

class TstBootPartition : public QObject
{
    Q_OBJECT
private slots:
    void bootBinariesFound();
    void bootBinariesAbsentWhenFileMissing();
    void bootBinariesAbsentWithoutPartitionTable();
    void exfatIsUnreadable();
    void gemstoneLinuxWithoutConfigIni();
    void beagleyAiGemstoneLinuxWithoutConfigIni();
    void configIniIsEnough();
    void androidBootPartition();
    void unusedGptEntryIsAbsent();
    void unreadableAfterOpen();
    void partitionNotFat();
    void compressedHeadIsInspected();
    void uncompressedImageIsInspectedAsItIs();
    void compressedNonDiskImageFallsBack();
    void truncatedCompressedImageIsNotInspected();
    void noTemporarySpaceIsNotInspected();
    void imageThatCannotBeOpenedIsNotInspected();
    void headExtractionOutcomes();
    void largeFirstPartitionIsNotInspected();
    void partitionTableAtStart();
};

static FatFile file(const char *name83, const QByteArray &contents)
{
    FatFile f;
    f.shortName83 = name83;
    f.contents = contents;
    return f;
}

static QList<FatFile> bootFiles(bool withUboot = true)
{
    QList<FatFile> files;
    files.append(file("TIBOOT3 BIN", "tiboot3-data"));
    files.append(file("TISPL   BIN", "tispl-data"));
    if (withUboot)
        files.append(file("U-BOOT  IMG", "uboot-data"));
    return files;
}

void TstBootPartition::bootBinariesFound()
{
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, bootFiles(), {}, true));
    const BootBinaries b = readBootBinaries(path);
    QCOMPARE(b.result, BootBinariesResult::Found);
    QCOMPARE(b.contents[0], QByteArray("tiboot3-data"));
    QCOMPARE(b.contents[1], QByteArray("tispl-data"));
    QCOMPARE(b.contents[2], QByteArray("uboot-data"));
}

void TstBootPartition::bootBinariesAbsentWhenFileMissing()
{
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, bootFiles(false)));
    QCOMPARE(readBootBinaries(path).result, BootBinariesResult::Absent);
}

void TstBootPartition::bootBinariesAbsentWithoutPartitionTable()
{
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, QByteArray(4 * 1024 * 1024, '\0'));
    QCOMPARE(readBootBinaries(path).result, BootBinariesResult::Absent);
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::NotGemstone);
}

void TstBootPartition::exfatIsUnreadable()
{
    QByteArray disk = makeFatDisk(FatKind::Fat16, bootFiles());
    // BPB_BytsPerSec (offset 11 of partition 1, at LBA 2048) = 0 reads as exFAT
    disk[2048 * 512 + 11] = 0;
    disk[2048 * 512 + 12] = 0;
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, disk);
    const BootBinaries b = readBootBinaries(path);
    QCOMPARE(b.result, BootBinariesResult::Unreadable);
    QVERIFY(!b.reason.isEmpty());
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::Unreadable);
}

void TstBootPartition::gemstoneLinuxWithoutConfigIni()
{
    QList<FatFile> files;
    files.append(file("UENV    TXT", "x"));
    FatFile rd = file("GEMSTO~1GZ ", "initramfs");
    rd.longName = "gemstone-image-rd-t3-gem-o1.cpio.gz";
    files.append(rd);
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, files));
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::Supported);
}

void TstBootPartition::beagleyAiGemstoneLinuxWithoutConfigIni()
{
    QList<FatFile> files;
    files.append(file("UENV    TXT", "x"));
    FatFile rd = file("GEMSTO~1GZ ", "initramfs");
    rd.longName = "gemstone-image-rd-beagley-ai.cpio.gz";
    files.append(rd);
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, files));
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::Supported);
}

void TstBootPartition::configIniIsEnough()
{
    QList<FatFile> files = bootFiles();
    files.append(file("CONFIG  INI", "[all]\n"));
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, files));
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::Supported);
}

void TstBootPartition::androidBootPartition()
{
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, bootFiles()));
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::NotGemstone);
}

void TstBootPartition::unusedGptEntryIsAbsent()
{
    QByteArray disk = makeFatDisk(FatKind::Fat16, bootFiles(), {}, true);
    // Zero GPT entry 1 (LBA 2). The reader checks no GPT CRCs, so they are left as they are.
    disk.replace(2 * 512, 128, QByteArray(128, '\0'));
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, disk);
    QCOMPARE(readBootBinaries(path).result, BootBinariesResult::Absent);
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::NotGemstone);
}

void TstBootPartition::unreadableAfterOpen()
{
    QByteArray disk = makeFatDisk(FatKind::Fat16, bootFiles());
    // First root entry (tiboot3.bin): first cluster beyond the partition
    const int entry = 2048 * 512 + (1 + 2 * 32) * 512;
    disk[entry + 26] = char(0xF0);
    disk[entry + 27] = char(0xFF);
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, disk);
    QCOMPARE(readBootBinaries(path).result, BootBinariesResult::Unreadable);
}

void TstBootPartition::partitionNotFat()
{
    QByteArray disk = makeFatDisk(FatKind::Fat16, bootFiles());
    disk[2048 * 512 + 510] = 0;
    disk[2048 * 512 + 511] = 0;
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, disk);
    QCOMPARE(readBootBinaries(path).result, BootBinariesResult::Absent);
    QCOMPARE(inspectBootPartition(path).support, CustomizationSupport::NotGemstone);
}

// Compresses bytes into an .xz file holding just that one stream, as images are shipped
static bool writeXz(const QString &path, const QByteArray &bytes)
{
    struct archive *a = archive_write_new();
    archive_write_add_filter_xz(a);
    archive_write_set_format_raw(a);
    bool ok = archive_write_open_filename(a, QFile::encodeName(path).constData()) == ARCHIVE_OK;
    struct archive_entry *e = archive_entry_new();
    archive_entry_set_pathname(e, "disk.img");
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_size(e, bytes.size());
    ok = ok && archive_write_header(a, e) == ARCHIVE_OK
         && archive_write_data(a, bytes.constData(), bytes.size()) == bytes.size();
    archive_entry_free(e);
    ok = archive_write_close(a) == ARCHIVE_OK && ok;
    archive_write_free(a);
    return ok;
}

// A Gemstone disk. In a real image more partitions follow the boot partition,
// and the head is cut one 4 KiB block past its end, so by default there is
// something there.
static QByteArray gemstoneDisk(bool morePartitions = true)
{
    QList<FatFile> files = bootFiles();
    files.append(file("CONFIG  INI", "[all]\n"));
    QByteArray disk = makeFatDisk(FatKind::Fat16, files, {}, true);
    if (morePartitions)
        disk += QByteArray(1024 * 1024, '\0');
    return disk;
}

void TstBootPartition::compressedHeadIsInspected()
{
    QStandardPaths::setTestModeEnabled(true);
    const QByteArray disk = gemstoneDisk();
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xz = dir.filePath("disk.img.xz");
    QVERIFY(writeXz(xz, disk));
    QCOMPARE(inspectBootPartition(xz).support, CustomizationSupport::NotGemstone);
    QCOMPARE(inspectLocalImage(xz).support, CustomizationSupport::Supported);
}

void TstBootPartition::uncompressedImageIsInspectedAsItIs()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryFile tmp;
    const QString path = writeTemp(tmp, makeFatDisk(FatKind::Fat16, bootFiles()));
    QCOMPARE(inspectLocalImage(path).support, CustomizationSupport::NotGemstone);
}

// Only "this is not a compressed disk image" falls back to the raw answer
void TstBootPartition::compressedNonDiskImageFallsBack()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xz = dir.filePath("data.xz");
    QVERIFY(writeXz(xz, QByteArray(128 * 1024, '\0')));
    QCOMPARE(inspectLocalImage(xz).support, CustomizationSupport::NotGemstone);
}

// A disk image that cannot be decompressed far enough is not "not Gemstone"
void TstBootPartition::truncatedCompressedImageIsNotInspected()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xz = dir.filePath("disk.img.xz");
    QVERIFY(writeXz(xz, gemstoneDisk(false)));
    const BootPartitionInspection result = inspectLocalImage(xz);
    QCOMPARE(result.support, CustomizationSupport::NotInspected);
    QVERIFY(!result.reason.isEmpty());
}

// No room for the temporary head: CacheLocation lies under a regular file
void TstBootPartition::noTemporarySpaceIsNotInspected()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xz = dir.filePath("disk.img.xz");
    QVERIFY(writeXz(xz, gemstoneDisk()));
    const QString notADir = dir.filePath("home");
    QFile f(notADir);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();

    const QByteArray home = qgetenv("HOME");
    qputenv("HOME", QFile::encodeName(notADir));
    const BootPartitionInspection result = inspectLocalImage(xz);
    qputenv("HOME", home);
    QVERIFY2(QStandardPaths::writableLocation(QStandardPaths::CacheLocation).startsWith(QDir::homePath()),
             "CacheLocation is expected under HOME in test mode");
    QCOMPARE(result.support, CustomizationSupport::NotInspected);
    QVERIFY(!result.reason.isEmpty());
}

// Not yet there (still being copied) or locked: a later try may succeed
void TstBootPartition::imageThatCannotBeOpenedIsNotInspected()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString missing = dir.filePath("missing.img");
    const BootPartitionInspection raw = inspectBootPartition(missing);
    QCOMPARE(raw.support, CustomizationSupport::NotInspected);
    QVERIFY(!raw.reason.isEmpty());
    const BootPartitionInspection local = inspectLocalImage(missing);
    QCOMPARE(local.support, CustomizationSupport::NotInspected);
    QVERIFY(!local.reason.isEmpty());
}

// A compressed disk image whose first partition ends at about 1 GiB. Only the
// partition table is there: extraction decides from the first 64 KiB.
static QByteArray largeFirstPartitionDisk()
{
    QByteArray disk(64 * 1024, '\0');
    const quint32 start = 2048, count = 2 * 1024 * 1024;
    memcpy(disk.data() + 446 + 8, &start, 4);
    memcpy(disk.data() + 446 + 12, &count, 4);
    disk[510] = char(0x55);
    disk[511] = char(0xAA);
    return disk;
}

void TstBootPartition::headExtractionOutcomes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString head = dir.filePath("head");
    QString failure;

    const QString disk = dir.filePath("disk.img.xz");
    QVERIFY(writeXz(disk, gemstoneDisk()));
    QCOMPARE(extractImageHead(disk, head, {}, &failure), HeadExtraction::Extracted);
    QVERIFY(failure.isEmpty());

    const QString data = dir.filePath("data.xz");
    QVERIFY(writeXz(data, QByteArray(128 * 1024, '\0')));
    QCOMPARE(extractImageHead(data, head, {}, &failure), HeadExtraction::NotDiskImage);
    QVERIFY(failure.isEmpty());

    const QString large = dir.filePath("large.img.xz");
    QVERIFY(writeXz(large, largeFirstPartitionDisk()));
    QCOMPARE(extractImageHead(large, head, {}, &failure), HeadExtraction::TooLarge);
    QVERIFY(!failure.isEmpty());

    const QString truncated = dir.filePath("truncated.img.xz");
    QVERIFY(writeXz(truncated, gemstoneDisk(false)));
    QCOMPARE(extractImageHead(truncated, head, {}, &failure), HeadExtraction::Failed);
    QVERIFY(!failure.isEmpty());
}

// Beyond what is held back: not known to be Gemstone or not, so customized as before
void TstBootPartition::largeFirstPartitionIsNotInspected()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xz = dir.filePath("large.img.xz");
    QVERIFY(writeXz(xz, largeFirstPartitionDisk()));
    const BootPartitionInspection result = inspectLocalImage(xz);
    QCOMPARE(result.support, CustomizationSupport::NotInspected);
    QVERIFY(!result.reason.isEmpty());
}

void TstBootPartition::partitionTableAtStart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QString error;

    QTemporaryFile raw;
    QVERIFY(hasPartitionTable(writeTemp(raw, gemstoneDisk()), &error));
    QVERIFY(error.isEmpty());

    const QString xz = dir.filePath("disk.img.xz");
    QVERIFY(writeXz(xz, gemstoneDisk()));
    QVERIFY(!hasPartitionTable(xz, &error));
    QVERIFY(error.isEmpty());

    QVERIFY(!hasPartitionTable(dir.filePath("missing.img"), &error));
    QVERIFY(!error.isEmpty());
}

QTEST_APPLESS_MAIN(TstBootPartition)
#include "tst_bootpartition.moc"
