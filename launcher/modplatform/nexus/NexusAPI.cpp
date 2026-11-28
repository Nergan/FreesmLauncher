// SPDX-License-Identifier: GPL-3.0-only

#include "NexusAPI.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

#include "Application.h"
#include "net/NetJob.h"
#include "net/Upload.h"

namespace {

constexpr auto s_graphqlUrl = "https://api.nexusmods.com/v2/graphql";

QByteArray graphqlBody(const QString& query, const QJsonObject& variables)
{
    QJsonObject payload;
    payload.insert("query", query);
    if (!variables.isEmpty())
        payload.insert("variables", variables);
    return QJsonDocument(payload).toJson(QJsonDocument::Compact);
}

QString jsonString(const QJsonValue& value)
{
    if (value.isString())
        return value.toString();
    if (value.isDouble())
        return QString::number(static_cast<qint64>(value.toDouble()));
    return {};
}

QString sortSelection(const std::optional<ResourceAPI::SortingMethod>& sorting)
{
    const QString name = sorting.has_value() ? sorting->name : QString();
    if (name == "downloads")
        return "{ downloads: { direction: DESC } }";
    if (name == "updatedAt" || name == "updated" || name == "newest")
        return "{ updatedAt: { direction: DESC } }";
    return "{ relevance: { direction: DESC } }";
}

std::pair<NetJob::Ptr, QByteArray*> postGraphql(const QString& jobName, const QByteArray& body)
{
    auto netJob = makeShared<NetJob>(jobName, APPLICATION->network());
    auto [action, response] = Net::Upload::makeByteArray(QUrl(QString::fromLatin1(s_graphqlUrl)), body);
    netJob->addNetAction(action);
    return { netJob, response };
}

bool graphqlFailed(const QJsonDocument& doc, QString* message)
{
    const auto errors = doc.object().value("errors").toArray();
    if (errors.isEmpty())
        return false;
    if (message)
        *message = errors.first().toObject().value("message").toString("Nexus Mods returned an error");
    return true;
}

ModPlatform::IndexedPack::Ptr packFromNode(const QJsonObject& node)
{
    const QString modId = jsonString(node.value("modId"));
    const QString status = node.value("status").toString();
    if (modId.isEmpty())
        return {};
    if (!status.isEmpty() && status != "published")
        return {};

    auto pack = std::make_shared<ModPlatform::IndexedPack>();
    pack->provider = ModPlatform::ResourceProvider::NEXUS;
    pack->addonId = modId;
    // Numeric slug so project matching uses the display name, while links can still find the id.
    pack->slug = modId;
    pack->name = node.value("name").toString();
    QString summary = node.value("summary").toString();
    if (node.value("adultContent").toBool())
        summary = summary.isEmpty() ? QStringLiteral("[18+]") : QStringLiteral("[18+] %1").arg(summary);
    pack->description = summary;
    pack->logoUrl = node.value("thumbnailUrl").toString();
    if (pack->logoUrl.isEmpty())
        pack->logoUrl = node.value("pictureUrl").toString();
    pack->websiteUrl = NexusAPI::websiteUrlForMod(modId);
    const QString author = node.value("author").toString();
    if (!author.isEmpty())
        pack->authors.append({ author, QString() });
    pack->extraDataLoaded = true;
    pack->versionsLoaded = false;
    return pack;
}

}  // namespace

QList<ResourceAPI::SortingMethod> NexusAPI::getSortingMethods() const
{
    return { { 1, "relevance", QObject::tr("Sort by Relevance") },
             { 2, "downloads", QObject::tr("Sort by Downloads") },
             { 3, "updatedAt", QObject::tr("Sort by Last Updated") } };
}

QString NexusAPI::websiteUrlForMod(const QString& modId)
{
    return QStringLiteral("https://www.nexusmods.com/minecraft/mods/%1?tab=files").arg(modId);
}

Task::Ptr NexusAPI::searchProjects(SearchArgs&& args, Callback<QList<ModPlatform::IndexedPack::Ptr>>&& callbacks) const
{
    QJsonObject filter;
    QJsonArray gameDomain;
    QJsonObject minecraft;
    minecraft.insert("value", "minecraft");
    minecraft.insert("op", "EQUALS");
    gameDomain.append(minecraft);
    filter.insert("gameDomainName", gameDomain);

    if (args.search.has_value() && !args.search->trimmed().isEmpty()) {
        QJsonArray nameStemmed;
        QJsonObject match;
        match.insert("value", args.search->trimmed());
        match.insert("op", "MATCHES");
        nameStemmed.append(match);
        filter.insert("nameStemmed", nameStemmed);
    }

    const QString query = QStringLiteral(
                              "query($filter: ModsFilter) {"
                              "  mods(filter: $filter, sort: [%1], offset: %2, count: %3) {"
                              "    totalCount"
                              "    nodes { modId name summary thumbnailUrl pictureUrl author adultContent status }"
                              "  }"
                              "}")
                              .arg(sortSelection(args.sorting))
                              .arg(args.offset)
                              .arg(pageSize);

    QJsonObject variables;
    variables.insert("filter", filter);
    auto [netJob, response] = postGraphql(QStringLiteral("Nexus::Search"), graphqlBody(query, variables));

    QObject::connect(netJob.get(), &NetJob::succeeded, [response, callbacks] {
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(*response, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            callbacks.on_fail(parseError.errorString(), -1);
            return;
        }
        QString error;
        if (graphqlFailed(doc, &error)) {
            callbacks.on_fail(error, -1);
            return;
        }

        QList<ModPlatform::IndexedPack::Ptr> packs;
        const auto nodes = doc.object().value("data").toObject().value("mods").toObject().value("nodes").toArray();
        for (const auto& node : nodes) {
            if (auto pack = packFromNode(node.toObject()))
                packs.append(pack);
        }
        callbacks.on_succeed(packs);
    });

    auto weak = netJob.toWeakRef();
    QObject::connect(netJob.get(), &NetJob::failed, [weak, callbacks](const QString& reason) {
        int networkErrorCode = -1;
        if (auto job = weak.lock()) {
            if (auto* failed = job->getFailedActions().value(0))
                networkErrorCode = failed->replyStatusCode();
        }
        callbacks.on_fail(reason, networkErrorCode);
    });
    QObject::connect(netJob.get(), &NetJob::aborted, [callbacks] {
        if (callbacks.on_abort)
            callbacks.on_abort();
    });
    return netJob;
}

Task::Ptr NexusAPI::getProjectVersions(VersionSearchArgs&& args, Callback<QVector<ModPlatform::IndexedVersion>>&& callbacks) const
{
    const QString modId = args.pack ? args.pack->addonId.toString() : QString();
    if (modId.isEmpty()) {
        callbacks.on_fail("Missing Nexus mod id", -1);
        return nullptr;
    }

    const QString query = QStringLiteral(
        "query($modId: ID!, $gameId: ID!) {"
        "  modFiles(modId: $modId, gameId: $gameId) { fileId name version category }"
        "}");
    QJsonObject variables;
    variables.insert("modId", modId);
    variables.insert("gameId", QString::number(minecraftGameId));
    auto [netJob, response] = postGraphql(QStringLiteral("Nexus::Files"), graphqlBody(query, variables));

    QObject::connect(netJob.get(), &NetJob::succeeded, [response, callbacks, args] {
        QVector<ModPlatform::IndexedVersion> versions;
        QStringList fileNames;
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(*response, &parseError);
        if (parseError.error == QJsonParseError::NoError) {
            QString error;
            if (!graphqlFailed(doc, &error)) {
                const auto files = doc.object().value("data").toObject().value("modFiles").toArray();
                for (const auto& fileValue : files) {
                    const auto file = fileValue.toObject();
                    const QString name = file.value("name").toString();
                    if (!name.isEmpty())
                        fileNames.append(name);
                }
            }
        }

        // File names are shown for context. uri from this API is a file name, not a download URL.
        // The download-link endpoint is premium-only (403 for free users). Do not invent nxm:// links.
        if (args.pack && !fileNames.isEmpty()) {
            QString body = args.pack->description;
            body += QStringLiteral("\n\n**Files on Nexus Mods** (download them on the website):\n\n");
            for (const auto& name : fileNames)
                body += QStringLiteral("- %1\n").arg(name);
            args.pack->extraData.body = body;
            args.pack->extraDataLoaded = true;
        }
        callbacks.on_succeed(versions);
    });

    QObject::connect(netJob.get(), &NetJob::failed, [callbacks](const QString& reason) {
        // The file list is optional. The page still offers "Open on Nexus Mods".
        qWarning() << "Nexus file list failed:" << reason;
        QVector<ModPlatform::IndexedVersion> versions;
        callbacks.on_succeed(versions);
    });
    QObject::connect(netJob.get(), &NetJob::aborted, [callbacks] {
        if (callbacks.on_abort)
            callbacks.on_abort();
    });
    return netJob;
}

std::pair<Task::Ptr, QByteArray*> NexusAPI::getProjects(QStringList addonIds) const
{
    Q_UNUSED(addonIds)
    const QString query = QStringLiteral("query { __typename }");
    return postGraphql(QStringLiteral("Nexus::GetProjects"), graphqlBody(query, {}));
}

std::optional<QString> NexusAPI::getSearchURL(const SearchArgs&) const
{
    return {};
}

std::optional<QString> NexusAPI::getInfoURL(const QString& id) const
{
    if (id.isEmpty())
        return {};
    return websiteUrlForMod(id);
}

std::optional<QString> NexusAPI::getVersionsURL(const VersionSearchArgs&) const
{
    return {};
}

std::optional<QString> NexusAPI::getDependencyURL(const DependencySearchArgs&) const
{
    return {};
}

void NexusAPI::loadIndexedPack(ModPlatform::IndexedPack&, QJsonObject&) const {}

ModPlatform::IndexedVersion NexusAPI::loadIndexedPackVersion(QJsonObject&, ModPlatform::ResourceType) const
{
    return {};
}

QJsonArray NexusAPI::documentToArray(QJsonDocument&) const
{
    return {};
}

void NexusAPI::loadExtraPackInfo(ModPlatform::IndexedPack&, QJsonObject&) const {}
