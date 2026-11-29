#include "direnvmanager.h"
#include "direnvtr.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>

#include <extensionsystem/iplugin.h>

#include <QMenu>

#include <memory>

namespace Direnv::Internal {

/**
 * @brief Plugin entry point. Creates the manager and the menu "Tools > Direnv".
 */
class DirenvPlugin final : public ExtensionSystem::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "Direnv.json")

public:
    void initialize() final
    {
        m_manager = std::make_unique<DirenvManager>();

        const char menuId[] = "Direnv.Menu";
        Core::ActionContainer *menu = Core::ActionManager::createMenu(menuId);
        menu->menu()->setTitle(Tr::tr("Direnv"));
        Core::ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

        Core::ActionBuilder(this, "Direnv.Reload")
            .setText(Tr::tr("Reload Environment"))
            .addToContainer(menuId)
            .addOnTriggered(m_manager.get(), &DirenvManager::reload);
        Core::ActionBuilder(this, "Direnv.Allow")
            .setText(Tr::tr("Allow .envrc and Reload"))
            .addToContainer(menuId)
            .addOnTriggered(m_manager.get(), &DirenvManager::allow);
    }

private:
    std::unique_ptr<DirenvManager> m_manager;
};

} // namespace Direnv::Internal

#include "direnvplugin.moc"
