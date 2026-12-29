# Options shared by the NixOS and home-manager modules.
{ lib, pkgs }:

let
  inherit (lib) mkOption mkEnableOption types;
in
{
  enable = mkEnableOption "wallpiper, a Wallpaper Engine translation layer";

  package = mkOption {
    type = types.package;
    default = pkgs.callPackage ./package.nix { };
    defaultText = lib.literalMD "wallpiper built from this flake against your `pkgs`";
    description = "The wallpiper package (wallpiperd, wallpiperctl and the spawnable portals).";
  };

  portal = mkOption {
    type = types.enum [
      "hyprland"
      "sway"
      "cosmic"
      "i3"
      "gnome"
      "kde"
    ];
    example = "hyprland";
    description = ''
      Which wallpiper portal to use (sets `WALLPIPER_PORTAL`). The `gnome`
      and `kde` portals also install their shell extension / Plasma
      wallpaper plugin.
    '';
  };

  portalPackage = mkOption {
    type = types.nullOr types.package;
    default = null;
    description = ''
      Package for the externally managed `gnome` or `kde` portal. Defaults to
      the one built from this flake when `portal` is `gnome` or `kde`.
    '';
  };

  environment = mkOption {
    type = types.attrsOf (
      types.oneOf [
        types.str
        types.path
        types.int
        types.float
      ]
    );
    default = { };
    example = lib.literalExpression ''
      {
        WALLPIPER_TRAY_OPTS = "notray";
        WALLPIPER_PROTON_BIN = "/home/me/.steam/root/compatibilitytools.d/GE-Proton10-1/proton";
      }
    '';
    description = ''
      Extra environment variables for wallpiperd. See
      docs/ENVIRONMENT_VARIABLES.md or `wallpiperd --help` for the full list.
    '';
  };

  steamRun = {
    enable = mkOption {
      type = types.bool;
      default = true;
      description = ''
        Run wallpiperd inside `steam-run`. Proton is a Python script that runs
        FHS-linked Wine binaries, which generally fails when started directly
        on NixOS. Disable this if you provide an FHS environment some other
        way (e.g. nix-ld).
      '';
    };

    package = mkOption {
      type = types.package;
      default = pkgs.steam-run;
      defaultText = lib.literalExpression "pkgs.steam-run";
      description = "The `steam-run` package (unfree: needs `allowUnfree`).";
    };
  };

  systemd = {
    enable = mkOption {
      type = types.bool;
      default = true;
      description = "Start wallpiperd as a systemd user service with the graphical session.";
    };
  };
}
