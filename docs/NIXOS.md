## NixOS / home-manager

wallpiper ships a flake with packages, an overlay, a home-manager module and a
NixOS module.

### home-manager (recommended)

Add the flake to your inputs:

```nix
{
  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs/nixpkgs-unstable";
    home-manager.url = "github:nix-community/home-manager";
    home-manager.inputs.nixpkgs.follows = "nixpkgs";

    wallpiper.url = "github:shdwmtr/wallpiper";
    wallpiper.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs = { nixpkgs, home-manager, wallpiper, ... }: {
    homeConfigurations."me" = home-manager.lib.homeManagerConfiguration {
      # steam-run is unfree
      pkgs = import nixpkgs { system = "x86_64-linux"; config.allowUnfree = true; };
      modules = [
        wallpiper.homeManagerModules.default
        ./home.nix
      ];
    };
  };
}
```

Then in `home.nix`:

```nix
programs.wallpiper = {
  enable = true;
  portal = "hyprland"; # hyprland | sway | cosmic | i3 | gnome | kde

  # Optional: any WALLPIPER_* variable, see ENVIRONMENT_VARIABLES.md
  environment = {
    WALLPIPER_TRAY_OPTS = "native";
  };
};
```

This installs `wallpiperd`/`wallpiperctl`, exports the environment to your
shell (so `wallpiperctl check-config` sees it), and adds a `wallpiper.service`
systemd user unit started with your graphical session:

```sh
$ systemctl --user status wallpiper
$ journalctl --user -u wallpiper -f
```

For the Wayland portals, your compositor needs to export `WAYLAND_DISPLAY` to
the systemd user environment (the home-manager Hyprland/Sway modules and uwsm
already do this).

### NixOS

```nix
{
  imports = [ inputs.wallpiper.nixosModules.default ];
  nixpkgs.config.allowUnfree = true;

  programs.wallpiper = {
    enable = true;
    portal = "hyprland";
  };
}
```

The options are the same as for the home-manager module.

### Options

| Option | Default | Description |
| --- | --- | --- |
| `enable` | `false` | Enable wallpiper. |
| `package` | built from the flake | wallpiperd, wallpiperctl and the spawnable portals. |
| `portal` | (required) | Sets `WALLPIPER_PORTAL`. |
| `portalPackage` | flake's gnome/kde portal | Externally managed portal for `gnome`/`kde`. |
| `environment` | `{}` | Extra `WALLPIPER_*` variables. |
| `steamRun.enable` | `true` | Run wallpiperd inside `steam-run`, since Proton needs an FHS environment. Turn it off if you use nix-ld or similar. |
| `steamRun.package` | `pkgs.steam-run` | |
| `systemd.enable` | `true` | Install and start the user service. |

### Without the modules

```sh
$ nix run github:shdwmtr/wallpiper#wallpiper -- --help
$ nix build github:shdwmtr/wallpiper#wallpiper-kde
```

Or use `overlays.default`, which provides `wallpiper`, `wallpiper-kde` and
`wallpiper-gnome`.

### Notes

* Everything wallpiperd needs (preload library, Vulkan layer, `dwmapi.dll`,
  portal binaries) lives in `$out/lib/wallpiper`, because wallpiperd looks for
  them next to its own executable.
* `kde`: the Plasma wallpaper plugin and QML module are installed into your
  profile. Restart plasmashell, then pick *Wallpiper* under
  System Settings -> Wallpaper -> Wallpaper type.
* `gnome`: the extension is installed and enabled through home-manager's
  `programs.gnome-shell.extensions`. The GNOME portal is written against
  GNOME 50's mutter. On other GNOME releases the package is marked broken.

[Jump back to README](../README.md#usage5)
