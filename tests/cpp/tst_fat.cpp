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

QTEST_APPLESS_MAIN(TstFat)
#include "tst_fat.moc"
