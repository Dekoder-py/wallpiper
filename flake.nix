{
  description = "wallpiper: native translation layer for Wallpaper Engine on Linux";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
      version = self.shortRev or self.dirtyShortRev or "dev";
    in
    {
      overlays.default = final: _prev: {
        wallpiper = final.callPackage ./nix/package.nix { inherit version; };
        wallpiper-gnome = final.callPackage ./nix/gnome.nix { inherit version; };
        wallpiper-kde = final.callPackage ./nix/kde.nix { inherit version; };
      };

      packages = forAllSystems (
        pkgs:
        let
          # Leave out portals that cannot build against this nixpkgs (e.g.
          # the GNOME portal on a GNOME release it was not written for).
          p = nixpkgs.lib.filterAttrs (_: drv: !(drv.meta.broken or false)) (self.overlays.default pkgs pkgs);
        in
        p // { default = p.wallpiper; }
      );

      homeManagerModules = {
        wallpiper = import ./nix/hm-module.nix self;
        default = self.homeManagerModules.wallpiper;
      };

      nixosModules = {
        wallpiper = import ./nix/nixos-module.nix self;
        default = self.nixosModules.wallpiper;
      };

      formatter = forAllSystems (pkgs: pkgs.nixfmt);
    };
}
