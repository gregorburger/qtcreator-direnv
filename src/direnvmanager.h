#pragma once

#include "direnvexport.h"

#include <utils/environment.h>
#include <utils/filepath.h>

#include <QFileSystemWatcher>
#include <QFutureInterface>
#include <QObject>
#include <QTimer>

#include <memory>

namespace ProjectExplorer {
class Project;
}
namespace Utils {
class Process;
}

namespace Direnv::Internal {

/**
 * @brief Keeps the system environment of Qt Creator in sync with direnv.
 *
 * Qt Creator has one system environment for the whole process. Builds, runs,
 * CMake, clangd and the terminal start from it. The manager runs
 * `direnv export json` in the directory of the active project and applies the
 * result to that environment. See "How it works" in README.md.
 */
class DirenvManager : public QObject
{
    Q_OBJECT

public:
    explicit DirenvManager(QObject *parent = nullptr);
    ~DirenvManager() override;

    /**
     * @brief Loads the environment of the active project again.
     */
    void reload();

    /**
     * @brief Runs `direnv allow` for the active project and loads its environment.
     */
    void allow();

private:
    enum class Wait {
        No,     ///< return at once, apply the result when direnv has finished
        Briefly ///< block for a short time, so that a fast direnv finishes first
    };

    void projectAdded(ProjectExplorer::Project *project);
    void startupProjectChanged(ProjectExplorer::Project *project);
    void systemEnvironmentChanged();

    void load(const Utils::FilePath &directory, Wait wait);
    void exportFinished();
    /** @return whether a variable of the project was changed */
    bool apply(const Utils::EnvironmentItems &items);
    void watch(const Utils::FilePaths &paths);
    void watchedPathChanged();
    void showBlocked(const QString &message);
    void startProgress();
    void stopProgress();
    Utils::Environment baseEnvironment() const;

    Utils::FilePath m_directory;        ///< directory of the running or last export
    Utils::FilePath m_loadedDirectory;  ///< directory that m_applied was exported for
    Utils::EnvironmentItems m_applied;  ///< changes of direnv that are in effect
    Utils::EnvironmentItems m_revert;   ///< changes that undo m_applied
    bool m_applying = false;            ///< true while this object changes the environment
    bool m_direnvMissingReported = false;

    std::unique_ptr<Utils::Process> m_process;
    std::unique_ptr<QFutureInterface<void>> m_progress;
    QFileSystemWatcher m_watcher;
    QList<Watch> m_watches; ///< watched files and their state after the last export
    QTimer m_reloadTimer;
};

} // namespace Direnv::Internal
