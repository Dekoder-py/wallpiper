{
  lib,
  stdenv,
  cmake,
  kdePackages,
  libGL,
  vulkan-headers,
  vulkan-loader,
  libx11,
  libxrandr,
  version ? "dev",
}:

stdenv.mkDerivation {
  pname = "wallpiper-kde";
  inherit version;

  src = lib.cleanSource ../.;

  nativeBuildInputs = [
    cmake
    kdePackages.extra-cmake-modules
    kdePackages.wrapQtAppsHook
  ];

  buildInputs = [
    kdePackages.qtbase
    kdePackages.qtdeclarative
    libGL
    vulkan-headers
    vulkan-loader
    libx11
    libxrandr
  ];

  dontWrapQtApps = true;

  cmakeDir = "../programs/wallpiper-portal-kde/native";

  postInstall = ''
    plasmadir=$out/share/plasma/wallpapers/dev.wallpiper.kde
    mkdir -p $plasmadir
    cp -r ../programs/wallpiper-portal-kde/extension/. $plasmadir/
  '';

  meta = {
    description = "KDE Plasma 6 portal for wallpiper";
    homepage = "https://github.com/shdwmtr/wallpiper";
    license = lib.licenses.mit;
    platforms = [ "x86_64-linux" ];
  };
}
