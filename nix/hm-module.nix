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
  target = config.wayland.systemd.target or "graphical-session.target";
in
{
  options.programs.wallpiper = import ./common-options.nix { inherit lib pkgs; };

  config = lib.mkIf cfg.enable (
    lib.mkMerge [
      {
        home.packages = [ cfg.package ] ++ lib.optional (wp.portalPackage != null) wp.portalPackage;

        # So `wallpiperctl check-config` in a shell sees the same settings.
        home.sessionVariables = wp.environment;

        systemd.user.services.wallpiper = lib.mkIf cfg.systemd.enable {
          Unit = {
            Description = "wallpiper: Wallpaper Engine translation layer";
            Documentation = "https://github.com/shdwmtr/wallpiper";
            PartOf = [ target ];
            After = [ target ];
          };

          Service = {
            ExecStart = wp.execStart;
            # Quote each assignment so values containing spaces survive systemd's
            # word splitting.
            Environment = lib.mapAttrsToList (n: v: "\"${n}=${v}\"") wp.environment;
            Restart = "on-failure";
            RestartSec = 5;
          };

          Install.WantedBy = [ target ];
        };
      }

      (lib.mkIf (cfg.portal == "gnome") {
        programs.gnome-shell = {
          enable = lib.mkDefault true;
          extensions = [ { package = wp.portalPackage; } ];
        };
      })
    ]
  );
}
