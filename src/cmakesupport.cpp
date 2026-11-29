#include "cmakesupport.h"

#include <cmakeprojectmanager/cmakeproject.h>
#include <cmakeprojectmanager/cmaketool.h>
#include <cmakeprojectmanager/cmaketoolmanager.h>
#include <cmakeprojectmanager/presetsparser.h>

#include <projectexplorer/devicesupport/devicemanager.h>
#include <projectexplorer/devicesupport/idevice.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/projectmanager.h>
#include <projectexplorer/taskhub.h>

#include <utils/environment.h>

#include <QLoggingCategory>

using namespace CMakeProjectManager;
using namespace ProjectExplorer;
using namespace Utils;

namespace Direnv::Internal {

namespace {

Q_LOGGING_CATEGORY(cmakeLog, "qtc.direnv.cmake", QtWarningMsg)

void registerCMakeTools()
{
    const IDevice::ConstPtr desktop = DeviceManager::defaultDesktopDevice();
    if (!desktop)
        return;

    Id first;
    for (std::unique_ptr<CMakeTool> &tool : CMakeToolManager::autoDetectCMakeTools(
             Environment::systemEnvironment().path(), desktop->rootPath())) {
        const FilePath command = tool->cmakeExecutable();
        const CMakeTool *known = CMakeToolManager::findByCommand(command);
        if (!known) {
            qCDebug(cmakeLog) << "registering" << command;
            known = tool.get();
            CMakeToolManager::registerCMakeTool(std::move(tool));
        }
        if (!first.isValid())
            first = known->id();
    }

    // A default that was saved in an earlier session can point to a CMake that no
    // longer exists, e.g. after a garbage collection of the nix store.
    const CMakeTool *defaultTool = CMakeToolManager::defaultCMakeTool();
    if (first.isValid() && (!defaultTool || !defaultTool->cmakeExecutable().isExecutableFile()))
        CMakeToolManager::setDefaultCMakeTool(first);
}

} // namespace

void refreshCMake(const FilePath &directory)
{
    registerCMakeTools();

#ifdef DIRENV_PRESET_KITS_IN_CONSTRUCTOR
    for (Project *project : ProjectManager::projects()) {
        auto cmakeProject = qobject_cast<CMakeProject *>(project);
        if (!cmakeProject || project->projectDirectory() != directory)
            continue;
        if (!cmakeProject->presetsData().havePresets)
            continue;
        qCDebug(cmakeLog) << "creating preset kits of" << project->displayName();
        // The attempt of the constructor left one error per preset.
        TaskHub::clearTasks(ProjectExplorer::Constants::TASK_CATEGORY_BUILDSYSTEM);
        cmakeProject->readPresets();
        cmakeProject->createKitsFromPresets();
    }
#else
    Q_UNUSED(directory)
#endif
}

} // namespace Direnv::Internal
