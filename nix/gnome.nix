{
  lib,
  stdenv,
  pkg-config,
  gobject-introspection,
  mutter,
  glib,
  gdk-pixbuf,
  libgbm,
  libGL,
  libdrm,
  libx11,
  libxrandr,
  version ? "dev",
}:

let
  mutterApi = mutter.passthru.libmutter_api_version;
  shellMajor = lib.versions.major mutter.version;
  uuid = "wallpiper-gnome@wallpiper.dev";
in
stdenv.mkDerivation {
  pname = "wallpiper-gnome";
  inherit version;

  src = lib.cleanSource ../.;

  strictDeps = true;

  nativeBuildInputs = [
    pkg-config
    gobject-introspection
  ];

  buildInputs = [
    mutter
    glib
    gdk-pixbuf
    libgbm
    libGL
    libdrm
    libx11
    libxrandr
  ]
  # libmutter's .pc lists a long Requires.private chain that pkg-config
  # resolves even for --cflags; reuse mutter's own inputs to satisfy it.
  ++ mutter.buildInputs
  ++ mutter.propagatedBuildInputs or [ ];

  # The Makefile pins the mutter API version of the GNOME release it was
  # written against; follow whatever mutter nixpkgs ships instead.
  postPatch = ''
    substituteInPlace programs/wallpiper-portal-gnome/native/Makefile \
      --replace-fail 'libmutter-18 mutter-cogl-18 mutter-clutter-18' \
                     'libmutter-${mutterApi} mutter-cogl-${mutterApi} mutter-clutter-${mutterApi}'
  '';

  buildFlags = [ "build-gnome" ];

  installPhase = ''
    runHook preInstall

    make -C programs/wallpiper-portal-gnome/native install PREFIX=$out

    extdir=$out/share/gnome-shell/extensions/${uuid}
    mkdir -p $extdir
    cp -r programs/wallpiper-portal-gnome/extension/. $extdir/

    # Let the extension find the typelib/library without relying on
    # gnome-shell's GI_TYPELIB_PATH, which does not include user profiles.
    substituteInPlace $extdir/extension.js \
      --replace-fail "import Wallpiper from 'gi://Wallpiper?version=1.0';" \
        "import GIRepository from 'gi://GIRepository';
    GIRepository.Repository.dup_default().prepend_search_path('$out/lib/girepository-1.0');
    GIRepository.Repository.dup_default().prepend_library_path('$out/lib');
    const {default: Wallpiper} = await import('gi://Wallpiper?version=1.0');"

    # Declare support for the shell version we were built against.
    sed -i 's/"shell-version": \[/"shell-version": ["${shellMajor}", /' $extdir/metadata.json

    runHook postInstall
  '';

  passthru.extensionUuid = uuid;

  meta = {
    description = "GNOME (Mutter) portal for wallpiper";
    homepage = "https://github.com/shdwmtr/wallpiper";
    license = lib.licenses.mit;
    platforms = [ "x86_64-linux" ];
    # The portal is written against GNOME 50's mutter API (it uses
    # cogl_context_get_egl_display, which later mutter releases removed).
    broken = shellMajor != "50";
  };
}
