/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include <QtTest>
#include <QFile>
#include "devicewrapper.h"
#include "devicewrapperfatpartition.h"
#include "fatimage.h"

class TstFat : public QObject
{
    Q_OBJECT
private slots:
    void labelBeforeFirstFile();
    void hiddenSystemFileIsFound();
    void fat12ReadBootBinaries();
    void fat12MultiClusterRoundTrip();
    void fat12EndOfChain();
    void fat12EntryStraddlesSector();
    void longNameOfThirteenCharacters();
};

void TstFat::labelBeforeFirstFile()
{
    QList<FatFile> files;
    files.append({"TIBOOT3 BIN", QByteArray("tiboot3-data"), 0x20, 0x18, {}});
    files.append({"TISPL   BIN", QByteArray("tispl-data"), 0x20, 0x18, {}});
    files.append({"U-BOOT  IMG", QByteArray("uboot-data"), 0x20, 0x18, {}});
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat16, files, "bootloader ")));
    QVERIFY(file.open(QIODevice::ReadWrite));
    DeviceWrapper dw(&file);
    auto *fat = dw.fatPartition(1);
    QVERIFY(fat->fileExists("tiboot3.bin"));
    QCOMPARE(fat->readFile("tiboot3.bin"), QByteArray("tiboot3-data"));
    QVERIFY(fat->fileExists("u-boot.img"));
}

void TstFat::hiddenSystemFileIsFound()
{
    QList<FatFile> files;
    files.append({"CONFIG  INI", QByteArray("x"), 0x27, 0x18, {}});
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat16, files)));
    QVERIFY(file.open(QIODevice::ReadWrite));
    DeviceWrapper dw(&file);
    auto *fat = dw.fatPartition(1);
    QVERIFY(fat->fileExists("config.ini"));
}

static QByteArray pattern(int size, char seed)
{
    QByteArray b(size, 0);
    for (int i = 0; i < size; i++)
        b[i] = char(seed + i * 7 + i / 251);
    return b;
}

void TstFat::fat12ReadBootBinaries()
{
    QList<FatFile> files;
    files.append({"TIBOOT3 BIN", QByteArray("tiboot3-data"), 0x20, 0x18, {}});
    files.append({"TISPL   BIN", QByteArray("tispl-data"), 0x20, 0x18, {}});
    files.append({"U-BOOT  IMG", QByteArray("uboot-data"), 0x20, 0x18, {}});
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat12, files)));
    QVERIFY(file.open(QIODevice::ReadWrite));
    DeviceWrapper dw(&file);
    auto *fat = dw.fatPartition(1);
    QCOMPARE(fat->readFile("tiboot3.bin"), QByteArray("tiboot3-data"));
    QCOMPARE(fat->readFile("tispl.bin"), QByteArray("tispl-data"));
    QCOMPARE(fat->readFile("u-boot.img"), QByteArray("uboot-data"));
}

void TstFat::fat12MultiClusterRoundTrip()
{
    // 1-cluster file first, so the big file starts at cluster 3 (odd).
    const QByteArray big = pattern(5 * 512 - 100, 3);
    const QByteArray config = pattern(3 * 1024, 11);
    QList<FatFile> files;
    files.append({"SMALL   TXT", QByteArray("s"), 0x20, 0x18, {}});
    files.append({"BIG     BIN", big, 0x20, 0x18, {}});
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat12, files)));
    QVERIFY(file.open(QIODevice::ReadWrite));
    {
        DeviceWrapper dw(&file);
        QCOMPARE(dw.fatPartition(1)->readFile("big.bin"), big);
    }
    {
        DeviceWrapper dw(&file);
        dw.fatPartition(1)->writeFile("config.ini", config);
        dw.sync();
    }
    DeviceWrapper dw(&file);
    auto *fat = dw.fatPartition(1);
    QCOMPARE(fat->readFile("config.ini"), config);
    QCOMPARE(fat->readFile("big.bin"), big);
    QCOMPARE(fat->readFile("small.txt"), QByteArray("s"));
}

void TstFat::fat12EndOfChain()
{
    // Two-cluster file at clusters 2,3; terminate with 0xFF8 instead of 0xFFF.
    const QByteArray data = pattern(2 * 512 - 10, 5);
    QList<FatFile> files;
    files.append({"TWO     BIN", data, 0x20, 0x18, {}});
    QByteArray disk = makeFatDisk(FatKind::Fat12, files);
    // Geometry of makeFatDisk(FatKind::Fat12): partition at LBA 2048,
    // 1 reserved sector, 2 FAT copies of 12 sectors each (see fatimage.cpp).
    const int kSector = 512, kPartStart = 2048, kReserved = 1, kFatSectors = 12;
    const int part = kPartStart * kSector;
    for (int copy = 0; copy < 2; copy++) {
        int off = part + kReserved * kSector + copy * kFatSectors * kSector + 3 + 3 / 2;   // entry 3: bytes 4..5
        disk[off] = char((uchar(disk[off]) & 0x0F) | 0x80);
        disk[off + 1] = char(0xFF);
    }
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, disk));
    QVERIFY(file.open(QIODevice::ReadWrite));
    DeviceWrapper dw(&file);
    QCOMPARE(dw.fatPartition(1)->readFile("two.bin"), data);
}

void TstFat::fat12EntryStraddlesSector()
{
    // 339 clusters occupy clusters 2..340, so the next chain starts at 341:
    // entry 341 lives at FAT bytes 511/512, across a sector boundary.
    const QByteArray first = pattern(339 * 512, 9);
    const QByteArray config = pattern(3 * 512, 21);
    QList<FatFile> files;
    files.append({"FIRST   BIN", first, 0x20, 0x18, {}});
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat12, files)));
    QVERIFY(file.open(QIODevice::ReadWrite));
    {
        DeviceWrapper dw(&file);
        dw.fatPartition(1)->writeFile("config.ini", config);
        dw.sync();
    }
    {
        DeviceWrapper dw(&file);
        auto *fat = dw.fatPartition(1);
        QCOMPARE(fat->readFile("config.ini"), config);
        QCOMPARE(fat->readFile("first.bin"), first);
    }
    // Both FAT copies must agree (geometry as in fat12EndOfChain)
    const int fatBytes = 12 * 512, fat1 = 2048 * 512 + 512;
    file.seek(fat1);
    const QByteArray copy1 = file.read(fatBytes);
    file.seek(fat1 + fatBytes);
    QCOMPARE(file.read(fatBytes), copy1);
}

void TstFat::longNameOfThirteenCharacters()
{
    // A long name that fills its LFN entry exactly has no terminator
    FatFile f;
    f.shortName83 = "ABCDEF~1TX ";
    f.contents = "x";
    f.longName = "abcdefghij.tx";
    QCOMPARE(f.longName.size(), 13);
    QTemporaryFile tmp;
    QFile file(writeTemp(tmp, makeFatDisk(FatKind::Fat16, {f})));
    QVERIFY(file.open(QIODevice::ReadWrite));
    DeviceWrapper dw(&file);
    QVERIFY(dw.fatPartition(1)->fileExists("abcdefghij.tx"));
}

QTEST_APPLESS_MAIN(TstFat)
#include "tst_fat.moc"
