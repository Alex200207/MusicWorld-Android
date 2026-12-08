package world.music.recreation;

/**
 * Contrato JNI con libmusicworld.so; los nombres y firmas deben coincidir con C.
 * Uso normal desde el hilo de interfaz: el estado nativo global no tiene bloqueos.
 * Los offsets de memoria y el formato admitido se explican en docs/CODIGO.md.
 */
final class NativeBridge {
    static { System.loadLibrary("musicworld"); }
    /** Carga la imagen expandida exacta y recibe la carpeta privada de guardado. */
    static native void boot(byte[] image, String filesFolder);
    /** Diagnóstico: adelanta hasta 100 ticks de 50 ms; no usar en el bucle visible. */
    static native void step(int ticks);
    /** Un tick WISE con reloj monotónico; es la ruta normal de ejecución. */
    static native void stepWiseTick();
    /** Excluye del reloj del juego el tiempo que permanece en segundo plano. */
    static native void setPaused(boolean paused);
    /** action: 0=pulsar, 1=soltar, 2=mover; x/y pertenecen al lienzo 240 x 378. */
    static native void touch(int action, int x, int y);
    /** output debe reservar al menos 240 x 378 enteros ARGB. */
    static native void pixels(int[] output);
    /** Extrae y vacía registros [operación, a, b, c, d] de la cola nativa. */
    static native int[] audioCommands();
    /** Copia un rango validado de audio desde la región RO del ejecutable. */
    static native byte[] audioData(int pointer, int length);
    /** [escena, subestado, relojMs, audioSolicitado, posiciónReservada, salir]. */
    static native int[] state();
}
