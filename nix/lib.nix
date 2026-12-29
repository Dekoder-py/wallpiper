{ lib, pkgs }:

cfg: rec {
  externallyManaged = cfg.portal == "gnome" || cfg.portal == "kde";

  portalPackage =
    if cfg.portalPackage != null then
      cfg.portalPackage
    else if cfg.portal == "gnome" then
      pkgs.callPackage ./gnome.nix { }
    else if cfg.portal == "kde" then
      pkgs.callPackage ./kde.nix { }
    else
      null;

  environment = {
    WALLPIPER_PORTAL = cfg.portal;
  }
  // lib.mapAttrs (_: toString) cfg.environment;

  # Point straight at lib/wallpiper: wallpiperd finds its helpers next to
  # /proc/self/exe.
  execStart =
    lib.optionalString cfg.steamRun.enable "${lib.getExe cfg.steamRun.package} "
    + "${cfg.package}/lib/wallpiper/wallpiperd";
}
