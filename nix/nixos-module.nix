self:
{
  config,
  lib,
  pkgs,
  ...
}:

let
  cfg = config.programs.wallpiper;
  wp = import ./lib.nix { inherit lib pkgs; } cfg;
in
{
  options.programs.wallpiper = import ./common-options.nix { inherit lib pkgs; };

  config = lib.mkIf cfg.enable {
    environment.systemPackages = [
      cfg.package
    ]
    ++ lib.optional (wp.portalPackage != null) wp.portalPackage;

    environment.sessionVariables = wp.environment;

    systemd.user.services.wallpiper = lib.mkIf cfg.systemd.enable {
      description = "wallpiper: Wallpaper Engine translation layer";
      documentation = [ "https://github.com/shdwmtr/wallpiper" ];
      partOf = [ "graphical-session.target" ];
      after = [ "graphical-session.target" ];
      wantedBy = [ "graphical-session.target" ];
      environment = wp.environment;
      serviceConfig = {
        ExecStart = wp.execStart;
        Restart = "on-failure";
        RestartSec = 5;
      };
    };
  };
}
