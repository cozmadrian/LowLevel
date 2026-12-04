# CrossPlatform-GL-Template

Squelette C++17 / OpenGL 3.3 Core / OpenGL ES 3.00 réutilisable pour démarrer un projet graphique ou shader temps réel multi-plateforme (Linux, macOS, Windows, Android) sans réécrire la plomberie OS.

## Architecture (couche moteur isolée)

- **Code à modifier pour ton projet** :
  - `src/App.h` : logique applicative (`onUpdate`, `onRender`, `formatWindowTitle`) utilisant `AppInput`.
  - `shaders/` : un seul jeu de shaders (format GLSL ES 3.00 `#version 300 es`, converti automatiquement vers `#version 330 core` sur desktop par `platform/Platform.h`).
  - `assets/` : textures, données, etc. (chargés via `loadBinaryAsset` / `loadTextAsset` / `loadImageRGBA` quel que soit l'OS).
- **Couche plateforme (à ne pas modifier)** :
  - `platform/Platform.h` : abstraction GL/GLES3, chargeur d'assets (`ifstream` / `AAssetManager`), compilateur shader auto-adaptatif, `ScreenQuad`, `stb_image`.
  - `platform/main.cc` : boucle GLFW (Linux / macOS / Windows + export GPU dédié) et `NativeActivity` + EGL (Android + gestes tactiles).

## Démarrer un nouveau projet

```bash
cp -r CrossPlatform-GL-Template MonNouveauProjet
cd MonNouveauProjet
make run
```

## Commandes `make`

```bash
make                 # Compile pour l'OS courant
make macos           # Compile ./CrossPlatformApp pour macOS
make linux           # Compile ./CrossPlatformApp sur Linux
make windows         # Compile ./CrossPlatformApp.exe (MSYS2/MinGW ou cross-compile)
make android         # Compile et signe ./CrossPlatformApp.apk (arm64-v8a, armeabi-v7a, x86_64)
make android-install # Installe l'APK sur téléphone via ADB
make clean-all       # Nettoie tous les dossiers de build
```

Sous Windows avec Visual Studio (sans GLFW pré-installé), lancer simplement `build_windows.bat` (CMake télécharge et lie statiquement GLFW 3.4 automatiquement).

## Renommer le projet

1. Changer `APP_NAME` en haut du [`Makefile`](Makefile) et `project(...)` dans [`CMakeLists.txt`](CMakeLists.txt).
2. Mettre à jour `package` et `android/res/values/strings.xml` dans `android/`.
