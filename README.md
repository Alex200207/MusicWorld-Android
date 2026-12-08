<p align="center">
  <img src="app/src/main/res/drawable-nodpi/music_world_logo.png" width="144" alt="Logotipo original de Music World">
</p>

# Music World · Android

Adaptación para Android de **Music World**, de Com2uS, a partir del ejecutable del LG Cookie Fresh GS290. El proyecto carga el código ARM original y conecta sus servicios de pantalla, entrada, sonido y archivos con Android.

[Instalación](#instalación) · [Compilación](#compilar-el-proyecto) · [Documentación del código](docs/CODIGO.md) · [Problemas frecuentes](#problemas-frecuentes)

| Dato | Configuración actual |
| :--- | :--- |
| Versión del proyecto | `1.0.0` · código `3` |
| Aplicación | `world.music.recreation` |
| APK disponible | [Descargar desde la primera release](https://github.com/Alex200207/MusicWorld-Android/releases/download/v1.0.0/MusicWorld-debug.apk) |
| Arquitectura | ARM de 32 bits · `armeabi-v7a` |
| Android mínimo | Android 6.0 · API 23 |
| Dispositivo utilizado | Samsung Galaxy S21 Ultra · SM-G998U |
| Interfaz del juego | Inglés |

La versión de la tabla procede de `app/build.gradle`. La APK se genera con firma de depuración; este repositorio no incluye una configuración de firma de publicación. La compatibilidad requiere que el teléfono admita aplicaciones ARM de **32 bits**, aunque su procesador sea de 64 bits.

## Instalación

### Desde el archivo APK

1. Descarga [MusicWorld-debug.apk desde Releases](https://github.com/Alex200207/MusicWorld-Android/releases/download/v1.0.0/MusicWorld-debug.apk) y cópiala al teléfono.
2. Abre el archivo con el administrador de archivos de Android.
3. Si Android lo solicita, permite instalar aplicaciones desde ese administrador.
4. Confirma la instalación y abre **Music World**.

El APK ya contiene el ejecutable y los recursos necesarios. No necesitas copiar el PXO por separado, instalar Python en el teléfono ni conectar el LG original.

### Por USB con ADB

Necesitas **Android SDK Platform-Tools** en el equipo. Activa **Depuración USB** en las opciones de desarrollador del teléfono, conecta el cable y acepta la autorización que aparezca en su pantalla.

Desde PowerShell, en la raíz del proyecto:

```powershell
adb devices -l
```

El teléfono debe aparecer con estado `device`. Usa su número de serie en los siguientes comandos:

```powershell
$deviceSerial = 'SERIAL_DEL_TELEFONO'
adb -s $deviceSerial install -r .\dist\MusicWorld-debug.apk
adb -s $deviceSerial shell am start -n world.music.recreation/.MainActivity
```

Sustituye `SERIAL_DEL_TELEFONO` por el identificador que muestre ADB en tu equipo.

`install -r` actualiza la aplicación conservando sus datos cuando la firma es compatible. No hace falta desinstalarla antes de una actualización normal. Desinstalar o borrar los datos de la aplicación elimina las partidas y preferencias locales.

## Uso

Toca la pantalla de título para entrar al menú original.

| Opción | Función |
| :--- | :--- |
| **Play** | Acceso a los modos de juego; los bloqueos dependen de la progresión original. |
| **JukeBox** | Reproductor de canciones. Esta pantalla reproduce música; no es una partida. |
| **Instruction** | Tutorial de los gestos y elementos del juego. |
| **Settings** | Ajustes originales de sonido, vibración y sincronización. |
| **High Score** | Consulta de puntuaciones. |

En el título y el menú principal hay un pequeño selector de visualización:

- **FULL:** ocupa toda la superficie disponible, ajustando ancho y alto por separado.
- **ORIG:** conserva la proporción del lienzo original de `240 × 378`; puede dejar bandas negras.

La elección se guarda en el teléfono. El botón Atrás de Android envía un toque al control de regreso del juego. Al pasar a otra aplicación se suspenden el reloj, la reproducción y la vibración; al volver se reanuda el funcionamiento.

## Compilar el proyecto

### Herramientas necesarias

| Herramienta | Versión o componente |
| :--- | :--- |
| JDK | 17 |
| Android SDK | Plataforma `android-35` |
| Android NDK | `27.1.12297006` |
| CMake del SDK | `3.22.1` |
| Platform-Tools | Para instalar y consultar el teléfono con `adb` |
| Python | 3, con el lanzador `py`; solo se utiliza su biblioteca estándar |
| Gradle | Wrapper incluido: `9.7.1` |
| Android Gradle Plugin | `8.8.2`, fijado en `build.gradle` |

Instala los componentes Android desde **SDK Manager** de Android Studio. En **SDK Tools**, activa la opción para mostrar los detalles de los paquetes y selecciona las versiones indicadas de NDK y CMake.

Si ya tienes las herramientas de línea de comandos del SDK y `sdkmanager` está en `PATH`, también puedes instalar estos componentes así:

```powershell
sdkmanager "platform-tools" "platforms;android-35" "build-tools;35.0.0" "ndk;27.1.12297006" "cmake;3.22.1"
sdkmanager --licenses
```

Configura la ubicación del SDK mediante `ANDROID_HOME` o un archivo `local.properties` en la raíz. Ejemplo para Windows:

```properties
sdk.dir=/ruta/al/Android/Sdk
```

`local.properties` es específico del equipo y está excluido de Git. Comprueba las herramientas antes de compilar:

```powershell
java -version
py --version
adb version
```

### Generar la APK

```powershell
.\tools\build.ps1
```

El script comprueba los hashes del PXO y del logotipo, compila Java y la biblioteca nativa, genera la APK y la copia a `dist/MusicWorld-debug.apk`. Al terminar muestra su SHA-256. La primera compilación requiere conexión para descargar Gradle y las dependencias de compilación.

Para comprobar únicamente los recursos:

```powershell
.\tools\check.ps1
```

También puedes invocar Gradle directamente:

```powershell
.\gradlew.bat :app:assembleDebug --no-daemon
```

En ese caso, el resultado queda en `app/build/outputs/apk/debug/app-debug.apk`; Gradle por sí solo no actualiza la copia de `dist/`.

Si PowerShell bloquea los scripts por su política de ejecución, puedes ejecutar el script de confianza únicamente para ese proceso:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\build.ps1
```

## Organización del proyecto

```text
Pxo/
├── README.md
├── app/
│   ├── build.gradle
│   └── src/main/
│       ├── AndroidManifest.xml
│       ├── assets/original/MusicWorld.decoded.pxo
│       ├── java/world/music/recreation/
│       │   ├── MainActivity.java
│       │   ├── NativeGameView.java
│       │   ├── NativeBridge.java
│       │   └── NativeAudio.java
│       ├── cpp/
│       │   ├── native_game.c
│       │   ├── abi_trampoline.S
│       │   └── CMakeLists.txt
│       └── res/                 # Logotipo e iconos del lanzador
├── dist/MusicWorld-debug.apk
├── docs/
│   ├── CODIGO.md
│   ├── cleanup-backup.json       # Ruta y hash del respaldo externo
│   └── cleanup.json              # Registro de la limpieza
├── tools/
│   ├── build.ps1
│   ├── check.ps1
│   └── verify_assets.py
└── gradle/wrapper/               # Gradle reproducible, con versión fijada
```

### Cómo se ejecuta el juego

1. `MainActivity` prepara la ventana y crea la vista del juego.
2. `NativeGameView` verifica y carga el PXO expandido a través de JNI.
3. `native_game.c` coloca el código y los datos en memoria, aplica las reubicaciones y prepara los servicios de compatibilidad.
4. El código ARM original genera las escenas y los píxeles. Android presenta ese framebuffer y convierte los toques a sus coordenadas originales.
5. `NativeAudio` atiende las solicitudes de música, efectos y vibración realizadas por el ejecutable.

El detalle de las clases, contratos JNI, servicios de plataforma, direcciones de memoria y reglas de mantenimiento está en **[Documentación del código](docs/CODIGO.md)**. Los comentarios del código explican las partes sensibles sin repetir cada instrucción.

## Partidas, preferencias y recursos

| Elemento | Ubicación o tratamiento |
| :--- | :--- |
| Partidas y ajustes del juego | Directorio privado `files/native-saves/` de la aplicación. |
| Preferencia FULL / ORIG | `SharedPreferences`, archivo lógico `music_world_ui`. |
| Audio temporal | Caché privada: archivos `pxo-<dirección>.mid` y `.wav`. Se crean a partir del ejecutable. |
| Recursos originales | Incluidos en `app/src/main/assets/original/MusicWorld.decoded.pxo`. |
| Icono Android | Logotipo original en `res/drawable-nodpi/music_world_logo.png`, con recursos adaptativos para el lanzador. |

La aplicación declara el permiso de vibración. No declara permisos de Internet ni acceso al almacenamiento compartido.

El cargador está preparado para **esta imagen concreta** del juego: su hash se comprueba tanto al arrancar como en las herramientas de compilación. Sustituirla por otro PXO requiere revisar el formato, las direcciones y los servicios; cambiar únicamente el nombre del archivo no basta.

## Problemas frecuentes

| Mensaje o síntoma | Qué comprobar |
| :--- | :--- |
| `adb` no se reconoce | Añade `platform-tools` al `PATH` o ejecuta ADB desde su carpeta. |
| Estado `unauthorized` en ADB | Desbloquea el teléfono y acepta la autorización de depuración USB. |
| ADB muestra varios dispositivos | Usa `-s` con el número de serie del teléfono. |
| `SDK location not found` | Revisa `local.properties` o `ANDROID_HOME`. |
| No encuentra NDK o CMake | Instala las versiones fijadas en `app/build.gradle`. |
| `INSTALL_FAILED_NO_MATCHING_ABIS` | El dispositivo no admite `armeabi-v7a`. Esta compilación no incluye ARM de 64 bits ni x86. |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | La app instalada tiene otra firma. Usa la misma clave de firma para actualizar sin borrar los datos. |
| `Original resource hash mismatch` | El PXO fue modificado o está incompleto; recupera la copia correcta del respaldo. |
| `Original data address unavailable` | El cargador no pudo reservar la dirección requerida por el código original en ese proceso. |
| Cambios de código que no aparecen en la APK | Ejecuta `tools/build.ps1`; revisa que estés instalando la copia nueva de `dist/`. |
| Se escucha una canción sin objetivos | Comprueba que estés en **Play**, y no en **JukeBox**. |

Para recoger registros de la aplicación desde PowerShell:

```powershell
$deviceSerial = 'SERIAL_DEL_TELEFONO'
$gameProcess = (adb -s $deviceSerial shell pidof world.music.recreation).Trim()
adb -s $deviceSerial logcat --pid=$gameProcess -s PXE MusicWorldTiming MusicWorldAudio AndroidRuntime
```

Ejecuta el comando con el juego abierto. Pulsa `Ctrl+C` para terminar la lectura. `MusicWorldTiming` registra cambios de escena y cadencia; `MusicWorldAudio` informa de fallos de reproducción; `PXE` muestra las llamadas de compatibilidad.

## Respaldo y limpieza

Se conservó fuera del proyecto un ZIP con los PXO originales, extracciones, herramientas de investigación y el prototipo anterior. Su ubicación y SHA-256 están en [`docs/cleanup-backup.json`](docs/cleanup-backup.json); los elementos retirados están registrados en [`docs/cleanup.json`](docs/cleanup.json).

Los registros publicados conservan el nombre y el hash del respaldo, sin rutas del equipo original. Ese respaldo no se incluye en GitHub y no es necesario para compilar o ejecutar la aplicación actual. Las carpetas `.gradle/`, `build/`, `app/build/` y `app/.cxx/` son productos de compilación y se regeneran cuando hacen falta.

`local.properties`, las preferencias del editor, los archivos `.env`, las claves de firma y `dist/` están excluidos de Git. La APK compilada se distribuye como archivo adjunto en Releases.

## Créditos

**Music World** y sus recursos originales pertenecen a Com2uS. El ejecutable de partida procede del firmware del LG Cookie Fresh GS290. Este repositorio contiene la adaptación y las herramientas de compatibilidad para Android.
