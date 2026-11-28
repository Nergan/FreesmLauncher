// SPDX-License-Identifier: GPL-3.0-only

#include "AggregatedModPage.h"

#include "AggregatedModModel.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/dialogs/ResourceDownloadDialog.h"
#include "ui_ResourcePage.h"

namespace ResourceDownload {

AggregatedModPage* AggregatedModPage::create(ModDownloadDialog* dialog,
                                             BaseInstance& instance,
                                             std::vector<std::unique_ptr<ResourceAPI>> apis)
{
    auto* page = new AggregatedModPage(dialog, instance, std::move(apis));
    auto* model = static_cast<ModModel*>(page->getModel());
    auto filterWidget = page->createFilterWidget();
    page->setFilterWidget(filterWidget);
    model->setFilter(page->getFilter());

    connect(model, &ResourceModel::versionListUpdated, page, &ResourcePage::versionListUpdated);
    connect(model, &ResourceModel::projectInfoUpdated, page, &ResourcePage::updateUi);
    connect(model, &QAbstractListModel::modelReset, page, &ResourcePage::modelReset);
    connect(model, &ResourceModel::providerListingsChanged, page, [page](const QModelIndex&) { page->updateProviderBox(); });
    return page;
}

AggregatedModPage::AggregatedModPage(ModDownloadDialog* dialog, BaseInstance& instance, std::vector<std::unique_ptr<ResourceAPI>> apis)
    : ModPage(dialog, instance)
{
    m_model = new AggregatedModModel(instance, std::move(apis));
    m_ui->packView->setModel(m_model);

    addSortings();

    connect(m_ui->sortByBox, &QComboBox::currentIndexChanged, this, &AggregatedModPage::triggerSearch);
    connect(m_ui->packView->selectionModel(), &QItemSelectionModel::currentChanged, this, &AggregatedModPage::onSelectionChanged);
    connect(m_ui->versionSelectionBox, &QComboBox::currentIndexChanged, this, &AggregatedModPage::onVersionSelectionChanged);
    connect(m_ui->resourceSelectionButton, &QPushButton::clicked, this, &AggregatedModPage::onResourceSelected);

    m_ui->packDescription->setMetaEntry(metaEntryBase());
}

std::unique_ptr<ModFilterWidget> AggregatedModPage::createFilterWidget()
{
    return ModFilterWidget::create(&static_cast<MinecraftInstance&>(m_baseInstance), true);
}

}  // namespace ResourceDownload
