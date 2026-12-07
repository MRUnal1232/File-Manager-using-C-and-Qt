#include "preview/textpreview.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace fm::preview;

class TestTextPreview : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString write(const QString &name, const QByteArray &data)
    {
        const QString p = QDir(m_tmp.path()).filePath(name);
        QFile f(p);
        if (f.open(QIODevice::WriteOnly))
            f.write(data);
        return p;
    }

private slots:
    void detectsText()
    {
        QVERIFY(looksLikeText("hello\nworld\n"));
        QVERIFY(looksLikeText(QStringLiteral("naïve café ✓").toUtf8()));
        QVERIFY(looksLikeText(QByteArray()));
        QVERIFY(!looksLikeText(QByteArray("\x7f" "ELF\x02\x01\x01\0\0\0", 10)));
        QVERIFY(!looksLikeText(QByteArray("PK\x03\x04\x14\0\x06\0", 8)));
    }

    void utf8CutMidCharacterIsStillText()
    {
        QByteArray s = QStringLiteral("ééééé").toUtf8();
        s.chop(1);
        QVERIFY(looksLikeText(s));
    }

    void loadsSmallFile()
    {
        const QString p = write(QStringLiteral("main.cpp"), "int main() { return 0; }\n");
        const TextPreview t = loadText(p);
        QCOMPARE(int(t.kind), int(Kind::Text));
        QCOMPARE(t.text, QStringLiteral("int main() { return 0; }\n"));
        QVERIFY(!t.truncated);
        QCOMPARE(t.language, QStringLiteral("cpp"));
    }

    void truncatesAtLineBoundary()
    {
        QByteArray data;
        for (int i = 0; i < 1000; ++i)
            data += "line " + QByteArray::number(i) + '\n';
        const QString p = write(QStringLiteral("big.txt"), data);
        const TextPreview t = loadText(p, 100);
        QVERIFY(t.truncated);
        QVERIFY(t.text.endsWith(QLatin1Char('\n')));
        QVERIFY(t.text.size() <= 100);
        QCOMPARE(t.size, qint64(data.size()));
    }

    void binaryFile()
    {
        const QString p = write(QStringLiteral("blob.bin"), QByteArray("\x00\x01\x02\x03garbage", 11));
        QCOMPARE(int(loadText(p).kind), int(Kind::Binary));
    }

    void utf16WithBom()
    {
        QByteArray data("\xFF\xFE", 2);
        const QString s = QStringLiteral("hi");
        data.append(reinterpret_cast<const char *>(s.utf16()), s.size() * 2);
        const QString p = write(QStringLiteral("u16.txt"), data);
        const TextPreview t = loadText(p);
        QCOMPARE(int(t.kind), int(Kind::Text));
        QCOMPARE(t.text, QStringLiteral("hi"));
    }

    void missingFile()
    {
        const TextPreview t = loadText(QDir(m_tmp.path()).filePath(QStringLiteral("nope")));
        QCOMPARE(int(t.kind), int(Kind::Unreadable));
        QVERIFY(!t.error.isEmpty());
    }

    void languages()
    {
        QCOMPARE(languageForFile(QStringLiteral("x/CMakeLists.txt")), QStringLiteral("cmake"));
        QCOMPARE(languageForFile(QStringLiteral("a.PY")), QStringLiteral("python"));
        QCOMPARE(languageForFile(QStringLiteral("a.hpp")), QStringLiteral("cpp"));
        QCOMPARE(languageForFile(QStringLiteral("notes.txt")), QStringLiteral("plain"));
    }
};

QTEST_GUILESS_MAIN(TestTextPreview)
#include "tst_textpreview.moc"
