// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "modplatform/ResourceAPI.h"

// Public Nexus Mods GraphQL v2. Search does not use an API key.
// Free accounts cannot obtain download URLs (the REST download endpoint returns 403).
// This client never synthesizes nxm:// links.
class NexusAPI : public ResourceAPI {
   public:
    static constexpr int minecraftGameId = 197;
    static constexpr int pageSize = 25;

    auto provider() const -> ModPlatform::ResourceProvider override { return ModPlatform::ResourceProvider::NEXUS; }

    auto getSortingMethods() const -> QList<ResourceAPI::SortingMethod> override;

    Task::Ptr searchProjects(SearchArgs&&, Callback<QList<ModPlatform::IndexedPack::Ptr>>&&) const override;
    Task::Ptr getProjectVersions(VersionSearchArgs&&, Callback<QVector<ModPlatform::IndexedVersion>>&&) const override;

    std::pair<Task::Ptr, QByteArray*> getProjects(QStringList addonIds) const override;

    auto getSearchURL(const SearchArgs& args) const -> std::optional<QString> override;
    auto getInfoURL(const QString& id) const -> std::optional<QString> override;
    auto getVersionsURL(const VersionSearchArgs& args) const -> std::optional<QString> override;
    auto getDependencyURL(const DependencySearchArgs& args) const -> std::optional<QString> override;

    void loadIndexedPack(ModPlatform::IndexedPack&, QJsonObject&) const override;
    ModPlatform::IndexedVersion loadIndexedPackVersion(QJsonObject& obj, ModPlatform::ResourceType) const override;
    QJsonArray documentToArray(QJsonDocument& obj) const override;
    void loadExtraPackInfo(ModPlatform::IndexedPack&, QJsonObject&) const override;

    static auto websiteUrlForMod(const QString& modId) -> QString;

   protected:
    QString debugName() const override { return "Nexus"; }
};
