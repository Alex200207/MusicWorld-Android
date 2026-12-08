# Documentación del código

[Volver al README](../README.md)

Esta guía describe el código presente en el proyecto. Las direcciones y los tamaños corresponden exclusivamente a la imagen `MusicWorld.decoded.pxo` que se distribuye con él.

## Recorrido de ejecución

```mermaid
flowchart TD
    A[MainActivity] --> B[NativeGameView]
    B -->|JNI: cargar, tick y entrada| C[NativeBridge]
    C --> D[native_game.c]
    D -->|Llamadas ARM / Thumb| E[Ejecutable original]
    E -->|Servicios de plataforma| F[abi_trampoline.S]
    F --> G[pxe_service]
    G --> H[Framebuffer y archivos privados]
    G --> I[Cola de audio y vibración]
    H -->|Píxeles| B
    I --> J[NativeAudio]
```

La lógica del juego permanece en el ejecutable. Java administra la ventana, los eventos de Android, la presentación del framebuffer y la salida de audio. C adapta los servicios del firmware y realiza las llamadas al binario. El ensamblador conserva el contrato de registros y pila al pasar del juego a esos servicios.

## Clases Java

### `MainActivity`

Punto de entrada declarado en el manifiesto. Configura la orientación vertical, mantiene la pantalla encendida y aplica el modo inmersivo. En Android 11 o posterior utiliza `WindowInsetsController`; en versiones anteriores utiliza las opciones de visibilidad de la ventana.

| Método | Responsabilidad |
| :--- | :--- |
| `onCreate()` | Preparar la ventana, crear `NativeGameView` y mostrarla. |
| `applyImmersiveFullscreen()` | Ocultar las barras del sistema y permitir recuperarlas mediante un gesto. |
| `onWindowFocusChanged()` | Recuperar el modo inmersivo cuando vuelve el foco. |
| `onPause()` / `onResume()` | Delegar la suspensión o reanudación del juego y el sonido. |
| `onDestroy()` | Detener los callbacks de la vista y liberar la salida de audio. |
| `onBackPressed()` | Delegar el regreso a la vista. |

### `NativeGameView`

Presenta el lienzo de `240 × 378` píxeles que produce el juego.

**Carga.** Lee el asset, comprueba su SHA-256 y llama a `NativeBridge.boot()`. Los errores de carga se muestran en la vista.

**Temporización.** `Choreographer` proporciona los callbacks alineados con VSYNC. La vista solicita un tick WISE aproximadamente cada **50 ms**, no en cada refresco de la pantalla. La tolerancia de 2 ms permite encajar el tick en VSYNC. Cuando hay un bloqueo largo se descartan ticks vencidos: no se ejecutan ráfagas para recuperar todo el tiempo perdido.

**Presentación.** `onDraw()` consulta el estado, copia el framebuffer convertido a ARGB y dibuja el bitmap sin filtrado. El reloj de simulación no depende del número de veces que Android solicite repintar.

**Coordenadas.** FULL calcula escalas X e Y independientes. ORIG utiliza una escala común y centra el rectángulo. La transformación inversa se aplica a los toques; los que quedan fuera del rectángulo original se descartan.

**Controles propios de Android.** El selector FULL/ORIG y la versión se superponen únicamente en las escenas `1` y `2`. Los eventos de ese selector se consumen antes de enviar entrada al ejecutable. La preferencia se conserva en `music_world_ui`.

**Ciclo de vida.** `background()` retira el callback, pausa el reloj nativo y suspende el audio. `resume()` reancla el reloj y registra un único callback. `close()` detiene los callbacks y libera el audio; no desmonta los mapas de memoria del cargador nativo.

### `NativeBridge`

Interfaz JNI estática. `System.loadLibrary("musicworld")` carga `libmusicworld.so`.

| Método | Contrato |
| :--- | :--- |
| `boot(image, filesFolder)` | Recibe la imagen completa y la ruta privada de archivos. Inicializa el cargador una vez por proceso. |
| `stepWiseTick()` | Ejecuta un tick normal utilizando el reloj monotónico. Es la ruta utilizada por la vista. |
| `setPaused(paused)` | Congela el tiempo o reancla su origen para excluir la pausa. |
| `step(ticks)` | Avance sintético: hasta 100 ticks de 50 ms. Se conserva para diagnóstico; la vista no lo utiliza. |
| `touch(action, x, y)` | Entrada en coordenadas originales: `0` pulsar, `1` soltar, `2` mover. |
| `pixels(output)` | Copia `240 × 378` enteros ARGB. El llamador debe reservar al menos esa cantidad. |
| `audioCommands()` | Devuelve y vacía la cola de comandos; cada registro contiene cinco enteros. |
| `audioData(pointer, length)` | Copia el audio solicitado desde la región RO validada del ejecutable. |
| `state()` | Devuelve seis enteros de diagnóstico, descritos abajo. |

Todas las llamadas utilizadas por la aplicación se realizan desde el hilo de interfaz. Los mapas, la cola y los contadores nativos son globales y no tienen sincronización para accesos concurrentes.

`state()` devuelve, en orden:

| Índice | Valor |
| :--- | :--- |
| `0` | Escena original. |
| `1` | Subestado original. |
| `2` | Tiempo del juego en milisegundos. |
| `3` | Indicador de reproducción solicitado desde el ejecutable. |
| `4` | Campo de posición de audio reservado; actualmente no se actualiza desde `MediaPlayer`. |
| `5` | Solicitud de salida de la aplicación. |

El indicador de audio refleja las solicitudes nativas, no una consulta en tiempo real al reproductor Android.

### `NativeAudio`

Consume la cola después de los ticks y los toques. Extrae los bytes de audio de la memoria nativa y los guarda en la caché privada para abrirlos con las API de Android.

- **MIDI:** `MediaPlayer`; se mantiene un reproductor y se libera antes de sustituirlo.
- **WAV:** `SoundPool`, con hasta ocho streams. Los efectos se cargan por dirección de recurso y esperan a que finalice la carga antes de reproducirse.
- **Vibración:** `Vibrator`, con `VibrationEffect` desde API 26. La duración se limita al intervalo de 1 a 5.000 ms.
- **Volumen:** se convierte la escala nativa de 0 a 7 en un valor entre 0 y 1.

`background()` suspende la salida y cancela la vibración; `resume()` recupera las reproducciones pausadas; `close()` libera el reproductor y el pool. Android proporciona su sintetizador MIDI, por lo que el timbre depende del dispositivo.

## Cargador nativo

### Imagen admitida

| Propiedad | Valor |
| :--- | :--- |
| Asset | `original/MusicWorld.decoded.pxo` |
| Tamaño | 8.456.605 bytes |
| Firma expandida | `PXO4` al principio del archivo |
| SHA-256 | `8c197796addd4d73e1f628c4304649f324c604355d5de776784e416a37d39281` |

El asset es la imagen **ya expandida**. El cargador Android no descomprime el archivo LGLZ original durante el arranque. Las herramientas de esa extracción se conservan en el respaldo externo.

### Memoria y reubicaciones

| Región o referencia | Tratamiento |
| :--- | :--- |
| Descriptor, offset de archivo `0x9F4` | Origen para convertir offsets de archivo en direcciones RO. |
| RO | Se copian `0x105060` bytes a un mapa inicialmente escribible, reservado con tamaño `0x106000`. |
| RW | Reserva de `0x800000` bytes solicitada en `0x01000000`. |
| Datos RW iniciales | Se copian `0x70AF04` bytes desde el archivo `0x105A54` a `rw + 0x1010`. |
| Zona sin inicializar | Parte de la reserva anónima; comienza a cero. |
| Framebuffer | Almacenamiento RGB565 de `240 × 400`; se presentan las primeras 378 filas. |

El cargador comprueba que la reserva RW se haya obtenido en la dirección requerida. No utiliza `MAP_FIXED` para reemplazar memoria que ya pertenezca al proceso.

El flujo de reubicaciones comienza en el offset `48`. Sus deltas localizan palabras que contienen punteros. Los registros de base RO reciben la dirección del mapa cargado; los punteros RW conservan sus direcciones originales, que dependen de la reserva fija indicada arriba.

Antes de ejecutar, se limpia la caché de instrucciones y RO pasa a permisos de lectura y ejecución. Los stubs de servicios siguen la misma secuencia: escribir primero, habilitar ejecución después.

### Puntos de entrada

Todos estos valores son **offsets del archivo expandido**, no direcciones virtuales intercambiables con los de RW.

| Offset | Uso en la adaptación |
| :--- | :--- |
| `0x1A9E8` | Entregar al ejecutable la tabla de servicios. |
| `0x1582` | Inicialización del juego. |
| `0x15E6` | Tick del temporizador WISE. |
| `0x165A` / `0x1664` / `0x166E` | Pulsar, soltar y mover. |
| `0x1562` | Adaptador de reloj reemplazado en la copia de memoria. |

`invoke()` calcula `ro + offset - descriptor` y activa el bit Thumb de la dirección antes de llamar. El archivo del asset permanece sin cambios.

### Reloj y cadencia

Son dos conceptos distintos:

1. **Tiempo transcurrido:** `CLOCK_MONOTONIC`, medido en milisegundos. `sync_clock()` actualiza la estructura compartida de hora, minuto, segundo y milisegundo en `0x0173FDAC`.
2. **Ticks WISE:** llamadas espaciadas 50 ms desde `Choreographer`. Cada tick deja que el temporizador original decida qué rutinas ejecutar.

El adaptador antiguo de `0x1562` estimaba milisegundos a partir de una API con resolución de segundos. Se sustituye en memoria por un salto a `game_clock()`. Al pausar se congela `clock_ms`; al reanudar se ajusta el ancla monotónica para excluir el tiempo en segundo plano.

La API de fecha `0x050/0x00C` mantiene en el código actual una fecha fija de compatibilidad y completa las horas, minutos y segundos con el reloj del juego. No representa la fecha del sistema Android.

### Servicios de plataforma

Se generan 128 tablas de 128 slots. Un stub ARM identifica la pareja grupo/slot y salta a `pxe_trampoline`, que llama a `pxe_service()`.

| Grupo | Responsabilidad de la adaptación |
| :--- | :--- |
| `0x01C`, `0x0A8`, `0x1C8` | Framebuffer, ancho de pantalla y operaciones de presentación o bloqueo. |
| `0x014` | Compatibilidad con la configuración del temporizador; Android realiza los ticks WISE. |
| `0x050`, `0x05C` | Consultas de fecha y reloj utilizadas por el ejecutable. |
| `0x044` | Propiedades consultadas por el juego, incluida la selección que produce la interfaz inglesa. |
| `0x068` | Copia de rutas UTF-16. |
| `0x038` | Existencia, apertura, lectura, escritura, cierre y eliminación de archivos privados. |
| `0x158`, `0x15C` | Solicitudes de reproducción, pausa, continuación, parada y volumen. |
| `0x06C` | Consulta de perfil de sonido; se entrega una estructura inicializada en modo normal. |
| `0x164` | Activación, intensidad solicitada y duración de vibración. |
| `0x030`, `0x048` | Compatibilidad con la búsqueda de servicios y la petición de salida. |

Las llamadas sin implementación generan `Unimplemented service` en Logcat y devuelven cero. Esta tabla describe los servicios implementados para el juego; no constituye una implementación general del SDK LG WISE.

### Puente ARM en ensamblador

`abi_trampoline.S` recibe los cuatro argumentos originales en `r0–r3` y el índice del servicio en `r12`. Guarda los registros y la dirección de retorno, reorganiza los argumentos de C y pasa también la pila original y el llamador a `pxe_service()`.

Tras la llamada, coloca el resultado en el `r0` guardado, restaura el contexto y vuelve con `bx lr`, permitiendo regresar al modo ARM o Thumb correspondiente. Los offsets de pila de este archivo dependen exactamente de su secuencia de `push` y reservas; deben mantenerse coherentes.

### Cola de audio

Cada comando contiene `[operación, a, b, c, d]`. La cola reserva 1.024 enteros y omite un comando nuevo si no cabe completo. `audioCommands()` devuelve los registros pendientes y reinicia el contador.

| Operación | Consumo en Java |
| :--- | :--- |
| `1` | Reproducir los bytes identificados por puntero y longitud. |
| `2` | Detener y liberar la música actual. |
| `3` / `4` | Pausar / continuar la música. |
| `5` | Ajustar volumen. |
| `6` / `7` | Iniciar / cancelar vibración. |

`audioData()` comprueba que el rango solicitado pertenezca a RO y que la longitud no supere 200.000 bytes. La implementación Java actual consume puntero y longitud para reproducir; no aplica todos los campos adicionales de la solicitud nativa, por ejemplo un posible parámetro de repetición.

### Archivos y estado del proceso

`filename()` convierte la ruta UTF-16 del firmware a un nombre local y conserva únicamente el nombre final saneado. Los archivos se guardan bajo `files/native-saves/`. El programa no escribe en las rutas `/LGAPP/...` del teléfono original ni necesita acceso al almacenamiento compartido.

Los descriptores se representan con índices de una tabla de 32 entradas, con el cero reservado para fallo. La escritura hace `fflush()` antes de devolver el resultado. Los mapas, las tablas y el estado nativo viven durante el proceso; una segunda llamada a `boot()` retorna si el mapa RO ya existe.

## Herramientas de construcción

| Archivo | Función |
| :--- | :--- |
| `tools/verify_assets.py` | Comprobar los hashes esperados del PXO y del logotipo. Sin dependencias Python externas. |
| `tools/check.ps1` | Ejecutar esa comprobación y propagar el fallo. |
| `tools/build.ps1` | Verificar recursos, compilar con Gradle y copiar la APK a `dist/`. |
| `CMakeLists.txt` | Generar `libmusicworld.so` desde C y ensamblador; enlazar el registro de Android. |
| `app/build.gradle` | Fijar paquete, versión, API, ABI, NDK y CMake. |

La comprobación de hashes valida la identidad de los recursos. Una compilación correcta valida la construcción del código. Ninguna de esas comprobaciones sustituye una prueba de ritmo, entrada, guardado y audio en el dispositivo.

## Mantenimiento

- Mantener sincronizados los nombres y firmas de `NativeBridge` con sus funciones JNI.
- Usar `stepWiseTick()` en la ruta normal. El avance sintético `step()` no debe incorporarse al bucle visible.
- Mantener una sola cadena de callbacks `Choreographer` y el acceso nativo en el hilo de interfaz.
- Conservar la transformación inversa de entrada cuando se cambie la presentación FULL/ORIG.
- Tratar los offsets y hashes como parte del formato de esta imagen; revisarlos antes de sustituir el binario.
- Compilar mediante `tools/build.ps1` cuando se necesite actualizar también la APK de `dist/`.
- Verificar los cambios de temporización a velocidad real en el teléfono. Los contadores `frame_19576_count` son una estimación basada en cambios de estado y del contador original, no una traza de instrucciones.

El respaldo anterior a la limpieza y su manifiesto se describen en [cleanup-backup.json](cleanup-backup.json). Las herramientas de ingeniería inversa archivadas no son dependencias de ejecución de esta aplicación.
