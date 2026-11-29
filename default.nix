{
  pkgs ? import <nixpkgs> { },
}:
rec {
  # The plugin alone: lib/qtcreator/plugins/libDirenv.so
  plugin = pkgs.callPackage ./package.nix { };

  # Qt Creator that loads the plugin. It also provides the desktop file, so it
  # can replace `qtcreator` in the list of installed packages.
  qtcreator = pkgs.qtcreator.withPackages [ plugin ];
}
