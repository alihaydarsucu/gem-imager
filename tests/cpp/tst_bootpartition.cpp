#include <QtTest>
#include <QFile>
#include "bootpartition.h"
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
    void configIniIsEnough();
    void androidBootPartition();
    void unusedGptEntryIsAbsent();
    void unreadableAfterOpen();
    void partitionNotFat();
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

QTEST_APPLESS_MAIN(TstBootPartition)
#include "tst_bootpartition.moc"
