{
  description = "Qt Creator plugin that loads the direnv environment of the active project";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      # Builds the plugin against the Qt Creator of the nixpkgs it is applied to.
      overlays.default = final: prev: {
        qtcreator-direnv = final.callPackage ./package.nix { };
        qtcreator-with-direnv = final.qtcreator.withPackages [ final.qtcreator-direnv ];
      };

      packages = forAllSystems (
        pkgs:
        let
          set = import ./default.nix { inherit pkgs; };
        in
        {
          inherit (set) plugin qtcreator;
          default = set.qtcreator;
        }
      );

      checks = forAllSystems (pkgs: {
        plugin = self.packages.${pkgs.stdenv.hostPlatform.system}.plugin;
      });
    };
}
