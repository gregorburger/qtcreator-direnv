#pragma once

#include <utils/environment.h>
#include <utils/filepath.h>
#include <utils/result.h>

#include <QByteArray>
#include <QDateTime>
#include <QString>

namespace Direnv::Internal {

/**
 * @brief Parses the output of `direnv export json`.
 *
 * The output is a JSON object that maps a variable name to its new value.
 * A `null` value means that the variable has to be removed.
 *
 * @param json standard output of direnv; empty if there is nothing to change
 * @return the changes, sorted by variable name
 */
Utils::Result<Utils::EnvironmentItems> parseExport(const QByteArray &json);

/**
 * @brief The state of a watched file on disk at one point in time.
 */
struct Watch
{
    Utils::FilePath path;
    bool exists = false;
    QDateTime modified; ///< modification time; invalid if the file does not exist

    /** @return the current state of @p path */
    static Watch capture(const Utils::FilePath &path);

    /** @return whether the file on disk differs from this state */
    bool isOutdated() const;
};

/**
 * @brief Returns the files that direnv watches for the loaded environment.
 *
 * direnv also records a modification time per file. It is not used: direnv can
 * record it before the `.envrc` itself changes the file.
 *
 * @param watches value of the `DIRENV_WATCHES` variable
 * @return the watched paths; empty if the value cannot be decoded
 */
Utils::FilePaths decodeWatches(const QString &watches);

/**
 * @brief Returns whether @p a and @p b differ in a variable of the project.
 *
 * `DIRENV_DIFF` and `DIRENV_WATCHES` are the bookkeeping of direnv. They can
 * change with every export and are not compared.
 */
bool differ(const Utils::EnvironmentItems &a, const Utils::EnvironmentItems &b);

/**
 * @brief Returns the changes that restore @p base after @p items were applied to it.
 */
Utils::EnvironmentItems revertItems(const Utils::Environment &base,
                                    const Utils::EnvironmentItems &items);

/**
 * @brief Returns whether every change in @p items is in effect in @p env.
 */
bool isApplied(const Utils::Environment &env, const Utils::EnvironmentItems &items);

/**
 * @brief Returns the value that @p items set for @p name, or an empty string.
 */
QString valueOf(const Utils::EnvironmentItems &items, const QString &name);

} // namespace Direnv::Internal
