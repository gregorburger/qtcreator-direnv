{
  lib,
  cmake,
  ninja,
  qt6,
  qtcreator,
  direnv,
  # The plugin is compiled with the compiler and the C++ library of Qt Creator.
  stdenv ? qtcreator.stdenv,
}:
stdenv.mkDerivation {
  pname = "qtcreator-direnv";
  version = "0.1.0";

  src = lib.fileset.toSource {
    root = ./.;
    fileset = lib.fileset.unions [
      ./CMakeLists.txt
      ./Direnv.json.in
      ./src
      ./tests
    ];
  };

  nativeBuildInputs = [
    cmake
    ninja
  ];

  buildInputs = [
    qtcreator.dev
    qtcreator
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qt5compat
    qt6.qtsvg
  ];

  dontWrapQtApps = true;

  doCheck = true;
  nativeCheckInputs = [ direnv ];
  preCheck = ''
    export QT_QPA_PLATFORM=offscreen
  '';

  meta = {
    description = "Qt Creator plugin that loads the direnv environment of the active project";
    license = lib.licenses.gpl3Only;
    platforms = lib.platforms.linux;
  };
}
