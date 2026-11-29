# Direnv plugin for Qt Creator

Loads the [direnv](https://direnv.net) environment of the active project into
Qt Creator. Qt Creator can then be started from the desktop menu, and a project
with an `.envrc` (for example one that says `use nix`) still gets its
environment. This is what the `mkhl.direnv` extension does for VS Code.

Works with Qt Creator 19 and 20 (built and run against 19.0.1 and 20.0.1). A
plugin must be built against the exact Qt Creator that loads it, which the nix
packaging takes care of.

## Install with nix

The package builds the plugin against the `qtcreator` of your nixpkgs. The
result `qtcreator` is Qt Creator wrapped to load the plugin. It includes the
desktop file, so it replaces the plain `qtcreator` package.

With flakes:

```nix
{
  inputs.qtcreator-direnv.url = "github:gregorburger/qtcreator-direnv";
  inputs.qtcreator-direnv.inputs.nixpkgs.follows = "nixpkgs";

  # in the configuration:
  #   environment.systemPackages =
  #     [ inputs.qtcreator-direnv.packages.${pkgs.stdenv.hostPlatform.system}.default ];
  # or add `inputs.qtcreator-direnv.overlays.default` to the overlays and use
  #   pkgs.qtcreator-with-direnv
}
```

Without flakes:

```nix
let
  qtcreator-direnv = import (pkgs.fetchFromGitHub {
    owner = "gregorburger";
    repo = "qtcreator-direnv";
    rev = "...";
    hash = "...";
  }) { inherit pkgs; };
in
{
  environment.systemPackages = [ qtcreator-direnv.qtcreator ];
}
```

`qtcreator-direnv.plugin` is the plugin alone, for
`pkgs.qtcreator.withPackages [ ... ]` or `qtcreator -pluginpath`. Note that
`withPackages` of nixpkgs joins the plugin paths without a space, so it only
works with a single plugin at the moment.

From a checkout:

```bash
nix-build -A plugin      # result/lib/qtcreator/plugins/libDirenv.so, runs the tests
nix-build -A qtcreator -o result-qtcreator
./result-qtcreator/bin/qtcreator
```

The nixpkgs must provide `qtcreator.dev`. Qt Creator 17 of NixOS 25.05 does
not have it.

## Requirements

- `direnv` in the `PATH` of the desktop session.
- For nix shells: [nix-direnv](https://github.com/nix-community/nix-direnv).
  Without its cache every export evaluates the shell again.

## Use

Open a project. If its directory, or a parent directory, has an `.envrc`, the
plugin loads it. The log of direnv is written to the "General Messages" pane.

- An `.envrc` that is not allowed yet shows an info bar with an "Allow" button.
- "Tools > Direnv > Reload Environment" loads the environment again.
- The environment is loaded again when a file changes that direnv watches
  (`.envrc`, files named by `watch_file`, the files of nix-direnv).
- `QT_LOGGING_RULES=qtc.direnv.debug=true` prints what the plugin does.

## How it works

Qt Creator keeps one "system environment" for the whole process
(`Utils::Environment::systemEnvironment()`). Build configurations, run
configurations, CMake, clangd, the terminal and the lookup of tools in `PATH`
start from it. The plugin changes this environment. It does not change the
environment of the Qt Creator process itself, so variables such as
`LD_LIBRARY_PATH` of the project cannot break Qt Creator.

1. When a project becomes the active project, the plugin runs
   `direnv export json` in the project directory. direnv gets the environment
   without the changes of the plugin, so it prints the complete set of changes.
2. The plugin applies the changes and emits `ICore::systemEnvironmentChanged`.
   Build configurations update their environment on this signal, and the CMake
   project manager runs CMake again.
3. The plugin decodes `DIRENV_WATCHES` and watches the listed files.
4. Since Qt Creator 20 a CMake project creates the kits of its presets in its
   constructor, which is before step 1. The plugin therefore registers the CMake of the new `PATH`
   and creates the preset kits again.

At project open the plugin waits up to 10 seconds for direnv, and the user
interface is blocked during that time. This way the first CMake run of the
project already has the right environment. If direnv takes longer (nix has to
build the shell), it continues in the background with a progress bar.

## Limitations

- There is one environment per Qt Creator window, the one of the active
  project. Other projects of the same session use it too.
- direnv runs in the project directory. An `.envrc` that exists only in the
  build directory is not used.
- Kits are global in Qt Creator and are restored at start, before any project
  is open. The plugin handles CMake: after loading the environment it registers
  the `cmake` that is in `PATH` and creates the kits of the CMake presets again
  (`src/cmakesupport.cpp`). Compilers and debuggers that are not named by a
  preset are still only searched in `PATH` at start.
- Local projects only, no remote devices.

## Development

```bash
nix-shell -A plugin
cmake -B build -G Ninja && ninja -C build && ctest --test-dir build
```

The sources of Qt Creator are the reference for its API:
`nix-build '<nixpkgs>' -A qtcreator.src`. Code that depends on the version of
Qt Creator is selected in `CMakeLists.txt` by `IDE_VERSION`.

## License

GPL-3.0-only with the Qt Company GPL Exception 1.0, the same as Qt Creator.
See `LICENSE` and `LICENSE.GPL3-EXCEPT`.
