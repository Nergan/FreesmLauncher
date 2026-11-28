// SPDX-License-Identifier: GPL-3.0-only

#include <QTest>

#include <modplatform/helpers/ProjectMatch.h>

class ProjectMatchTest : public QObject {
    Q_OBJECT

   private:
    static ModPlatform::IndexedPack::Ptr makePack(ModPlatform::ResourceProvider provider,
                                                   const QString& id,
                                                   const QString& slug,
                                                   const QString& name)
    {
        auto pack = std::make_shared<ModPlatform::IndexedPack>();
        pack->provider = provider;
        pack->addonId = id;
        pack->slug = slug;
        pack->name = name;
        return pack;
    }

   private slots:
    void test_matchKeyStripsLoaderSuffix()
    {
        QCOMPARE(ModPlatform::projectMatchKey("sodium-fabric", "Sodium"), QString("sodium"));
        QCOMPARE(ModPlatform::projectMatchKey("", "Sodium (Fabric)"), QString("sodium"));
    }

    void test_matchKeyKeepsDistinctProjects()
    {
        QVERIFY(ModPlatform::projectMatchKey("fabric-api", "Fabric API") != ModPlatform::projectMatchKey("api", "API"));
    }

    void test_numericSlugUsesName()
    {
        QCOMPARE(ModPlatform::projectMatchKey("1201", "Eclipse Shaders"), ModPlatform::projectMatchKey("", "Eclipse Shaders"));
    }

    void test_interleaveMergesProviders()
    {
        using Provider = ModPlatform::ResourceProvider;
        const QList<ModPlatform::IndexedPack::Ptr> modrinth = { makePack(Provider::MODRINTH, "sodium", "sodium", "Sodium"),
                                                                makePack(Provider::MODRINTH, "iris", "iris", "Iris") };
        const QList<ModPlatform::IndexedPack::Ptr> flame = { makePack(Provider::FLAME, "1", "sodium", "Sodium"),
                                                             makePack(Provider::FLAME, "2", "lithium", "Lithium") };
        const auto rows = ModPlatform::interleaveProjectLists({ modrinth, flame });

        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(0)->provider, Provider::MODRINTH);
        QCOMPARE(rows.at(0)->slug, QString("sodium"));
        QCOMPARE(rows.at(0)->alternates.size(), 1);
        QCOMPARE(rows.at(0)->alternates.at(0)->provider, Provider::FLAME);
        QCOMPARE(rows.at(1)->slug, QString("iris"));
        QCOMPARE(rows.at(2)->slug, QString("lithium"));
    }

    void test_foldKeepsNestedAlternate()
    {
        using Provider = ModPlatform::ResourceProvider;
        QList<ModPlatform::IndexedPack::Ptr> rows{ makePack(Provider::MODRINTH, "sodium", "sodium", "Sodium") };
        auto duplicate = makePack(Provider::MODRINTH, "sodium", "sodium", "Sodium");
        duplicate->alternates.append(makePack(Provider::FLAME, "1", "sodium", "Sodium"));

        const auto folded = ModPlatform::foldProjects(rows, { duplicate });

        QCOMPARE(rows.size(), 1);
        QCOMPARE(folded.appended.size(), 0);
        QCOMPARE(rows.at(0)->alternates.size(), 1);
        QCOMPARE(rows.at(0)->alternates.at(0)->provider, Provider::FLAME);
    }

    void test_sameProviderDoesNotCollapse()
    {
        using Provider = ModPlatform::ResourceProvider;
        const QList<ModPlatform::IndexedPack::Ptr> packs = { makePack(Provider::MODRINTH, "a", "sodium", "Sodium"),
                                                             makePack(Provider::MODRINTH, "b", "sodium-fabric", "Sodium Fabric") };
        const auto rows = ModPlatform::interleaveProjectLists({ packs });
        QCOMPARE(rows.size(), 2);
        QVERIFY(rows.at(0)->alternates.isEmpty());
    }
};

QTEST_GUILESS_MAIN(ProjectMatchTest)

#include "ProjectMatch_test.moc"
