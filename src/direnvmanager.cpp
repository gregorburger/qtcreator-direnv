#include "direnvmanager.h"

#include "cmakesupport.h"
#include "direnvexport.h"
#include "direnvtr.h"

#include <coreplugin/icore.h>
#include <coreplugin/messagemanager.h>
#include <coreplugin/progressmanager/progressmanager.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>

#include <utils/algorithm.h>
#include <utils/infobar.h>
#include <utils/qtcprocess.h>

#include <QLoggingCategory>

#include <chrono>

using namespace ProjectExplorer;
using namespace Utils;
using namespace std::chrono_literals;

namespace Direnv::Internal {

namespace {

Q_LOGGING_CATEGORY(direnvLog, "qtc.direnv", QtWarningMsg)

const char BLOCKED_INFO_ID[] = "Direnv.Blocked";
const char PROGRESS_ID[] = "Direnv.Load";

// The export of a cached nix-direnv environment takes a few seconds for a large
// shell. Waiting for it blocks the user interface, but it keeps the first CMake
// run of a project from starting with the wrong environment.
constexpr auto BRIEF_WAIT = 10s;
constexpr auto RELOAD_DELAY = 500ms;

void writeMessage(const QString &message)
{
    Core::MessageManager::writeSilently("direnv: " + message);
}

} // namespace

DirenvManager::DirenvManager(QObject *parent)
    : QObject(parent)
{
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(RELOAD_DELAY);
    connect(&m_reloadTimer, &QTimer::timeout, this, &DirenvManager::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, &DirenvManager::watchedPathChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
            this, &DirenvManager::watchedPathChanged);

    connect(ProjectManager::instance(), &ProjectManager::projectAdded,
            this, &DirenvManager::projectAdded);
    connect(ProjectManager::instance(), &ProjectManager::startupProjectChanged,
            this, &DirenvManager::startupProjectChanged);
    connect(Core::ICore::instance(), &Core::ICore::systemEnvironmentChanged,
            this, &DirenvManager::systemEnvironmentChanged);
}

DirenvManager::~DirenvManager()
{
    stopProgress();
}

void DirenvManager::reload()
{
    if (!m_directory.isEmpty())
        load(m_directory, Wait::No);
}

void DirenvManager::allow()
{
    if (m_directory.isEmpty())
        return;
    const FilePath direnv = baseEnvironment().searchInPath("direnv");
    if (direnv.isEmpty())
        return;

    Process process;
    process.setCommand({direnv, {"allow"}});
    process.setWorkingDirectory(m_directory);
    process.setEnvironment(baseEnvironment());
    process.runBlocking(10s);
    if (process.result() != ProcessResult::FinishedWithSuccess) {
        Core::MessageManager::writeFlashing(
            "direnv: " + Tr::tr("failed to allow the .envrc: %1").arg(process.cleanedStdErr()));
        return;
    }
    reload();
}

void DirenvManager::projectAdded(Project *project)
{
    // The first project becomes the active one right after this signal. Loading here
    // already puts the environment in place before the project is parsed.
    if (!ProjectManager::startupProject())
        load(project->projectDirectory(), Wait::Briefly);
}

void DirenvManager::startupProjectChanged(Project *project)
{
    if (!project) {
        m_process.reset();
        stopProgress();
        m_directory.clear();
        m_loadedDirectory.clear();
        watch({});
        apply({});
        return;
    }
    if (project->projectDirectory() != m_directory)
        load(project->projectDirectory(), Wait::Briefly);
}

void DirenvManager::systemEnvironmentChanged()
{
    if (m_applying || m_applied.isEmpty())
        return;
    // The system settings of Qt Creator replace the whole environment when the user
    // edits them. That removes the changes of direnv, so they are applied again.
    const Environment current = Environment::systemEnvironment();
    if (isApplied(current, m_applied))
        return;
    qCDebug(direnvLog) << "system environment was replaced, applying direnv again";
    const EnvironmentItems items = m_applied;
    m_applied.clear();
    m_revert.clear();
    apply(items);
}

Environment DirenvManager::baseEnvironment() const
{
    Environment base = Environment::systemEnvironment();
    base.modify(m_revert);
    return base;
}

void DirenvManager::load(const FilePath &directory, Wait wait)
{
    const Environment base = baseEnvironment();
    const FilePath direnv = base.searchInPath("direnv");
    if (direnv.isEmpty()) {
        if (!m_direnvMissingReported)
            writeMessage(Tr::tr("the direnv executable was not found in PATH"));
        m_direnvMissingReported = true;
        return;
    }

    m_reloadTimer.stop();
    m_process.reset();
    stopProgress();
    m_directory = directory;
    qCDebug(direnvLog) << "exporting" << directory;

    // direnv gets the environment without its own changes. It then prints the
    // complete set of changes each time, and no state has to be kept between runs.
    m_process = std::make_unique<Process>();
    m_process->setCommand({direnv, {"export", "json"}});
    m_process->setWorkingDirectory(directory);
    Environment environment = base;
    environment.set("TERM", "dumb"); // direnv then writes its log without colour codes
    m_process->setEnvironment(environment);
    connect(m_process.get(), &Process::done, this, &DirenvManager::exportFinished);
    m_process->start();

    if (wait == Wait::Briefly && m_process && m_process->waitForFinished(BRIEF_WAIT))
        return;
    if (m_process)
        startProgress();
}

void DirenvManager::exportFinished()
{
    QTC_ASSERT(m_process, return);
    // This slot can run inside Process::waitForFinished(), so the process must not
    // be deleted here.
    const std::unique_ptr<Process, void (*)(Process *)>
        process(m_process.release(), [](Process *p) { p->deleteLater(); });
    stopProgress();

    const QString log = process->cleanedStdErr().trimmed();
    const bool sameDirectory = m_loadedDirectory == m_directory;

    if (process->result() != ProcessResult::FinishedWithSuccess) {
        if (log.contains("is blocked")) {
            showBlocked(log);
        } else {
            Core::MessageManager::writeFlashing(
                Tr::tr("direnv: failed to load the environment of %1: %2")
                    .arg(m_directory.toUserOutput(), log.isEmpty() ? process->errorString() : log));
        }
        // After a failed reload the last good environment stays, as it does in a
        // shell. The environment of another project must not stay.
        if (!sameDirectory) {
            m_loadedDirectory.clear();
            watch({});
            apply({});
        }
        return;
    }

    Core::ICore::infoBar()->removeInfo(BLOCKED_INFO_ID);
    const Result<EnvironmentItems> items = parseExport(process->rawStdOut());
    if (!items) {
        Core::MessageManager::writeFlashing("direnv: " + items.error());
        return;
    }
    if (!log.isEmpty())
        Core::MessageManager::writeSilently(log);

    m_loadedDirectory = m_directory;
    watch(decodeWatches(valueOf(*items, "DIRENV_WATCHES")));
    const QString file = valueOf(*items, "DIRENV_FILE");
    if (!file.isEmpty()) {
        writeMessage(Tr::tr("loaded %1 (%n variable(s) changed)", nullptr, int(items->size()))
                         .arg(FilePath::fromUserInput(file).toUserOutput()));
    }
    if (!apply(*items))
        return;
    // Creating the preset kits runs a nested event loop. This slot can be called
    // while a project is being opened, so the call is delayed until that is done.
    QMetaObject::invokeMethod(
        this, [directory = m_directory] { refreshCMake(directory); }, Qt::QueuedConnection);
}

bool DirenvManager::apply(const EnvironmentItems &items)
{
    if (items == m_applied)
        return false;
    const bool changed = differ(items, m_applied);

    const Environment base = baseEnvironment();
    Environment::modifySystemEnvironment(m_revert);
    Environment::modifySystemEnvironment(items);
    m_revert = revertItems(base, items);
    m_applied = items;
    qCDebug(direnvLog) << "applied" << items.size() << "changes, relevant:" << changed;
    if (!changed)
        return false;

    // The build configurations listen to this signal and CMake runs again.
    m_applying = true;
    emit Core::ICore::instance()->systemEnvironmentChanged();
    m_applying = false;
    return true;
}

void DirenvManager::watch(const FilePaths &paths)
{
    const QStringList old = m_watcher.files() + m_watcher.directories();
    if (!old.isEmpty())
        m_watcher.removePaths(old);
    m_watches = Utils::transform(paths, &Watch::capture);

    // QFileSystemWatcher cannot watch a file that does not exist. direnv also lists
    // such files, e.g. an optional .envrc.local. Their directory is watched instead.
    QStringList watched;
    for (const Watch &watch : std::as_const(m_watches)) {
        if (watch.exists)
            watched.append(watch.path.toFSPathString());
        else if (watch.path.parentDir().isDir())
            watched.append(watch.path.parentDir().toFSPathString());
    }
    watched.removeDuplicates();
    if (!watched.isEmpty())
        m_watcher.addPaths(watched);
}

void DirenvManager::watchedPathChanged()
{
    // An export can change a watched file: nix-direnv watches and rewrites its own
    // cache file. Reloading on such a change would start the next export and never
    // end. Notifications during an export are therefore ignored, and later ones
    // count only if a file differs from its state after the last export.
    if (m_process)
        return;
    if (Utils::anyOf(m_watches, &Watch::isOutdated))
        m_reloadTimer.start();
}

void DirenvManager::showBlocked(const QString &message)
{
    InfoBar *infoBar = Core::ICore::infoBar();
    infoBar->removeInfo(BLOCKED_INFO_ID);
    InfoBarEntry info(BLOCKED_INFO_ID, message);
    info.setTitle("direnv");
    info.addCustomButton(
        Tr::tr("Allow"),
        [this] { allow(); },
        Tr::tr("Runs \"direnv allow\" and loads the environment."),
        InfoBarEntry::ButtonAction::Hide);
    infoBar->addInfo(info);
    writeMessage(message);
}

void DirenvManager::startProgress()
{
    m_progress = std::make_unique<QFutureInterface<void>>();
    m_progress->reportStarted();
    Core::ProgressManager::addTask(m_progress->future(),
                                   Tr::tr("Loading direnv environment"),
                                   PROGRESS_ID);
}

void DirenvManager::stopProgress()
{
    if (!m_progress)
        return;
    m_progress->reportFinished();
    m_progress.reset();
}

} // namespace Direnv::Internal
