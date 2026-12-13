{
  description = "Noc-X desktop shell for X11 and bspwm with the nx-picom compositor";

  inputs = {
    nixpkgs.url = "https://channels.nixos.org/nixos-unstable/nixexprs.tar.zst";
  };

  outputs =
    { self, nixpkgs }:
    let
      inherit (nixpkgs.lib) genAttrs getExe getExe' warn;

      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];

      rev = self.shortRev or self.dirtyShortRev or "unknown";

      forEachSystem =
        perSystem:
        genAttrs systems (
          system:
          let
            pkgs = nixpkgs.legacyPackages.${system};
          in
          perSystem { inherit pkgs system; }
        );
    in
    {
      overlays.default = final: prev: {
        noc-x = final.callPackage ./nix/package.nix { inherit rev; };
      };

      packages = forEachSystem (
        { pkgs, ... }:
        rec {
          noc-x = pkgs.callPackage ./nix/package.nix { inherit rev; };
          default = noc-x;
          # DEPRECATED: identical to `default`; kept for compat, warns on use.
          cuda = warn "noc-x: the `.#cuda` package output is deprecated and now identical to `.#default` (autoAddDriverRunpath is always applied); switch to `.#default`. This alias will be removed in the future." default;
        }
      );

      devShells = forEachSystem (
        { pkgs, system }:
        {
          default = pkgs.callPackage ./nix/devshell.nix {
            noc-x = self.packages.${system}.default;
          };
        }
      );

      apps = forEachSystem (
        { system, ... }:
        rec {
          default = noc-x;
          noc-x = {
            type = "app";
            program = getExe self.packages.${system}.default;
          };
          nx-picom = {
            type = "app";
            program = getExe' self.packages.${system}.default "nx-picom";
          };
        }
      );

      homeModules.default =
        { pkgs, lib, ... }:
        {
          imports = [ ./nix/home-module.nix ];
          programs.noc-x.package = lib.mkDefault self.packages.${pkgs.stdenv.hostPlatform.system}.default;
        };

      hjemModules.default =
        { pkgs, lib, ... }:
        {
          imports = [ ./nix/hjem-module.nix ];
          programs.noc-x.package = lib.mkDefault self.packages.${pkgs.stdenv.hostPlatform.system}.default;
        };

      nixosModules.default =
        { pkgs, lib, ... }:
        {
          imports = [ ./nix/nixos-module.nix ];
          programs.noc-x.package = lib.mkDefault self.packages.${pkgs.stdenv.hostPlatform.system}.default;
        };
    };
}
