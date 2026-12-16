#include <QtTest>
#include <QFile>
#include <QtEndian>
#include "../../app/streaming/video/ffmpeg-renderers/d3d11videoshaders.h"

class WindowsResourcesTest : public QObject
{
    Q_OBJECT
private slots:
    void packagedShadersAreValidDxbc_data()
    {
        QTest::addColumn<QString>("name");
        for (const auto* name : {"d3d11_vertex.fxc", "d3d11_overlay_pixel.fxc"}) {
            QTest::newRow(name) << QString::fromLatin1(name);
        }
        for (const auto* name : D3D11Video::shaderNames) {
            QTest::newRow(name) << QString::fromLatin1(name);
        }
    }

    void packagedShadersAreValidDxbc()
    {
        QFETCH(QString, name);
        QFile file(QStringLiteral(":/data/") + name);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        const auto bytes = file.readAll();
        QVERIFY(bytes.size() >= 32);
        QCOMPARE(bytes.first(4), QByteArray("DXBC"));
        const auto word = [&bytes](qsizetype offset) {
            return qFromLittleEndian<quint32>(bytes.constData() + offset);
        };
        QCOMPARE(word(24), quint32(bytes.size()));
        const auto count = word(28);
        QVERIFY(count > 0);
        QVERIFY(count <= quint32((bytes.size() - 32) / 4));
        QByteArray reflection;
        for (quint32 index = 0; index < count; ++index) {
            const auto offset = word(32 + index * 4);
            QVERIFY(offset <= quint32(bytes.size() - 8));
            const auto size = word(offset + 4);
            QVERIFY(size <= quint32(bytes.size()) - offset - 8);
            if (bytes.mid(offset, 4) == "RDEF") reflection = bytes.mid(offset + 8, size);
        }
        if (name == "d3d11_vertex.fxc" || name == "d3d11_overlay_pixel.fxc") return;

        // Reflect the SM5 resource table on any build machine. The offsets
        // in RDEF are relative to its payload, not the DXBC container.
        using namespace D3D11Video;
        const auto read = [&reflection](qsizetype offset) {
            return qFromLittleEndian<quint32>(reflection.constData() + offset);
        };
        QVERIFY(reflection.size() >= 20);
        QCOMPARE(read(16), 0xffff0500u); // ps_5_0
        QCOMPARE(read(0), 1u);
        const qsizetype buffer = read(4);
        QVERIFY(buffer + 24 <= reflection.size());
        QCOMPARE(read(buffer + 12), sizeof(Constants));
        QCOMPARE(read(buffer + 4), 4u);
        const qsizetype fields = read(buffer + 8);
        QVERIFY(fields + 4 * 40 <= reflection.size());
        QCOMPARE(read(fields + 4), offsetof(Constants, matrix));
        QCOMPARE(read(fields + 44), offsetof(Constants, offsets));
        QCOMPARE(read(fields + 84), offsetof(Constants, chromaOffset));
        QCOMPARE(read(fields + 124), offsetof(Constants, chromaTexMax));

        const qsizetype resources = read(8), bindings = read(12);
        QVERIFY(bindings + resources * 32 <= reflection.size());
        int buffers = 0;
        for (qsizetype i = 0; i < resources; ++i) {
            const auto binding = bindings + i * 32;
            if (read(binding + 4) != 0) continue; // D3D_SIT_CBUFFER
            ++buffers;
            QCOMPARE(read(binding + 20), bufferSlot);
        }
        QCOMPARE(buffers, 1);
    }

    void colorConversion()
    {
        using namespace D3D11Video;
        const auto rgb = [](const Constants& c, float y, float u, float v) {
            std::array<float, 3> result{};
            for (int i = 0; i < 3; ++i)
                result[i] = (y - c.offsets[0]) * c.matrix[i][0] +
                            (u - c.offsets[1]) * c.matrix[i][1] +
                            (v - c.offsets[2]) * c.matrix[i][2];
            return result;
        };
        for (const auto shader : {Ayuv, Y410}) {
            const auto c = conversion(ColorSpace::IdentityGbr, true, shader == Y410, shader);
            const auto pixel = rgb(c, 0.5f, 0.25f, 0.75f);
            QCOMPARE(pixel[0], 0.75f);
            QCOMPARE(pixel[1], 0.5f);
            QCOMPARE(pixel[2], 0.25f);
        }
        for (const auto space : {ColorSpace::Bt601, ColorSpace::Bt709, ColorSpace::Bt2020}) {
            for (bool full : {false, true}) {
                for (bool ten : {false, true}) {
                    for (const auto shader : {Yuv420, ten ? Y410 : Ayuv}) {
                        const float unit = ten ? (shader == Y410 ? 1.f / 1023 : 64.f / 65535) : 1.f / 255;
                        const float neutral = (ten ? 512 : 128) * unit;
                        const float black = full ? 0 : (ten ? 64 : 16) * unit;
                        const float white = (full ? (ten ? 1023 : 255) : (ten ? 940 : 235)) * unit;
                        const auto c = conversion(space, full, ten, shader);
                        for (float v : rgb(c, black, neutral, neutral)) QVERIFY(qAbs(v) < 1e-6f);
                        for (float v : rgb(c, white, neutral, neutral)) QVERIFY(qAbs(v - 1) < 1e-6f);
                    }
                }
            }
        }
        auto c = conversion(ColorSpace::Bt709, false, false, Yuv420);
        const auto red = rgb(c, 63.f / 255, 102.f / 255, 240.f / 255);
        QVERIFY(qAbs(red[0] - 1) < 0.005f && qAbs(red[1]) < 0.005f && qAbs(red[2]) < 0.005f);
        setChromaBounds(c, 1920, 1080, 1920, 1152, 0.5f, 0.0f);
        QCOMPARE(c.chromaOffset[0], 0.5f / 1920);
        QCOMPARE(c.chromaTexMax[0], 1.0f);
        QCOMPARE(c.chromaTexMax[1], 1079.0f / 1152);
    }
};

QTEST_GUILESS_MAIN(WindowsResourcesTest)
#include "test_windowsresources.moc"
