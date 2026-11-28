// SPDX-License-Identifier: GPL-3.0-only

#include "NexusResourcePages.h"

#include "minecraft/MinecraftInstance.h"
#include "modplatform/nexus/NexusAPI.h"
#include "ui/dialogs/ResourceDownloadDialog.h"
#include "ui/pages/modplatform/ModModel.h"
#include "ui_ResourcePage.h"

namespace ResourceDownload {

NexusModPage::NexusModPage(ModDownloadDialog* dialog, BaseInstance& instance) : ModPage(dialog, instance)
{
    m_model = new ModModel(instance, new NexusAPI(), Nexus::debugName(), Nexus::metaEntryBase());
    m_ui->packView->setModel(m_model);

    addSortings();

    connect(m_ui->sortByBox, &QComboBox::currentIndexChanged, this, &NexusModPage::triggerSearch);
    connect(m_ui->packView->selectionModel(), &QItemSelectionModel::currentChanged, this, &NexusModPage::onSelectionChanged);
    connect(m_ui->versionSelectionBox, &QComboBox::currentIndexChanged, this, &NexusModPage::onVersionSelectionChanged);
    connect(m_ui->resourceSelectionButton, &QPushButton::clicked, this, &NexusModPage::onResourceSelected);

    m_ui->packDescription->setMetaEntry(metaEntryBase());
}

std::unique_ptr<ModFilterWidget> NexusModPage::createFilterWidget()
{
    return ModFilterWidget::create(&static_cast<MinecraftInstance&>(m_baseInstance), true);
}

}  // namespace ResourceDownload
