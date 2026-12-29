{
  lib,
  stdenv,
  pkg-config,
  wayland-scanner,
  dbus,
  vulkan-headers,
  vulkan-loader,
  wayland,
  wayland-protocols,
  libGL,
  libgbm,
  libx11,
  libxrandr,
  libxcb,
  version ? "dev",
}:

# wallpiperd resolves every helper (preload .so, Vulkan layer, dwmapi.dll and
# the wallpiper-portal-* binaries) relative to the directory of its own
# executable, so everything has to live side by side in $out/lib/wallpiper.
stdenv.mkDerivation {
  pname = "wallpiper";
  inherit version;

  src = lib.cleanSource ../.;

  strictDeps = true;

  nativeBuildInputs = [
    pkg-config
    wayland-scanner
  ];

  buildInputs = [
    dbus
    vulkan-headers
    vulkan-loader
    wayland
    wayland-protocols
    libGL
    libgbm
    libx11
    libxrandr
    libxcb
  ];

  postPatch = ''
    patchShebangs x86_64-pc-windows-tcc/configure tools
  '';

  # The bundled tcc is built as a cross compiler for the PE shim and does not
  # survive the stdenv hardening flags.
  hardeningDisable = [ "fortify" ];

  makeFlags = [ "WAYLAND_SCANNER=wayland-scanner" ];

  buildFlags = [
    "build-core"
    "build-hyprland"
    "build-sway"
    "build-cosmic"
    "build-i3"
  ];

  enableParallelBuilding = false;

  installPhase = ''
    runHook preInstall

    libdir=$out/lib/wallpiper
    install -Dm755 -t $libdir \
      build/release/wallpiperd \
      build/release/wallpiperctl \
      build/release/libwallpiper-preload.so \
      build/release/libVkLayer_wallpiper_capture.so
    install -Dm644 build/release/dwmapi.dll $libdir/dwmapi.dll
    for portal in hyprland sway cosmic i3; do
      install -Dm755 build/release/wallpiper-portal-$portal $libdir/
    done

    mkdir -p $out/bin
    ln -s $libdir/wallpiperd $out/bin/wallpiperd
    ln -s $libdir/wallpiperctl $out/bin/wallpiperctl

    install -Dm644 LICENSE $out/share/licenses/wallpiper/LICENSE

    runHook postInstall
  '';

  meta = {
    description = "Native translation layer for Wallpaper Engine on Linux";
    homepage = "https://github.com/shdwmtr/wallpiper";
    license = lib.licenses.mit;
    platforms = [ "x86_64-linux" ];
    mainProgram = "wallpiperd";
  };
}
