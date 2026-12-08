package world.music.recreation;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.media.SoundPool;
import android.util.Log;
import android.os.Build;
import android.os.Vibrator;
import android.os.VibrationEffect;
import java.io.File;
import java.io.FileOutputStream;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/**
 * Salida Android para las solicitudes originales: MIDI en MediaPlayer,
 * WAV en SoundPool y vibración. Los archivos temporales quedan en caché privada.
 * El hilo de interfaz consume la cola después de cada tick o evento táctil.
 */
final class NativeAudio {
    private final Context context;
    private final SoundPool effects;
    private final Vibrator vibrator;
    private final Map<Integer, Integer> samples = new HashMap<>();
    private final Set<Integer> ready = new HashSet<>();
    private final Map<Integer, Boolean> waiting = new HashMap<>();
    private MediaPlayer music;
    private float volume = .7f;
    private boolean suspended, wasPlaying;
    int midiStarts, wavStarts;
    String error = "";

    NativeAudio(Context context) {
        this.context = context;
        vibrator = (Vibrator)context.getSystemService(Context.VIBRATOR_SERVICE);
        effects = new SoundPool.Builder().setMaxStreams(8).setAudioAttributes(new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
        effects.setOnLoadCompleteListener((pool, id, status) -> {
            if (status == 0) {
                ready.add(id);
                if (waiting.remove(id) != null && !suspended) { pool.play(id, volume, volume, 1, 0, 1); wavStarts++; }
            }
        });
    }
    /** Consume registros completos de cinco enteros y vacía la cola en C. */
    void dispatch() {
        int[] commands = NativeBridge.audioCommands();
        for (int i = 0; i + 4 < commands.length; i += 5) {
            int op = commands[i];
            try {
                if (op == 1) play(commands[i + 1], commands[i + 2]);
                else if (op == 2) stopMusic();
                else if (op == 3 && music != null && music.isPlaying()) { wasPlaying = true; music.pause(); }
                else if (op == 4 && music != null && wasPlaying && !suspended) { music.start(); wasPlaying = false; }
                else if (op == 5) { volume = Math.max(0, Math.min(7, commands[i + 2])) / 7f; if (music != null) music.setVolume(volume, volume); }
                else if (op == 6 && vibrator != null && !suspended) {
                    int ms = Math.max(1, Math.min(5000, commands[i + 1]));
                    if (Build.VERSION.SDK_INT >= 26) vibrator.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE));
                    else vibrator.vibrate(ms);
                } else if (op == 7 && vibrator != null) vibrator.cancel();
            } catch (Exception failure) { error = failure.toString(); Log.e("MusicWorldAudio", "Original audio request failed", failure); }
        }
    }
    /** Resuelve el recurso original por dirección; reutiliza los WAV ya cargados. */
    private void play(int pointer, int length) throws Exception {
        byte[] data = NativeBridge.audioData(pointer, length);
        boolean wav = data.length >= 12 && data[0] == 'R' && data[1] == 'I';
        File file = new File(context.getCacheDir(), "pxo-" + Integer.toHexString(pointer) + (wav ? ".wav" : ".mid"));
        if (!file.exists() || file.length() != data.length) try (FileOutputStream out = new FileOutputStream(file)) { out.write(data); }
        if (wav) {
            Integer id = samples.get(pointer);
            if (id == null) { id = effects.load(file.getPath(), 1); samples.put(pointer, id); }
            // SoundPool carga de forma asíncrona: reproducir antes de su callback
            // descartaría el primer efecto solicitado.
            if (ready.contains(id)) { effects.play(id, volume, volume, 1, 0, 1); wavStarts++; }
            else waiting.put(id, true);
        } else {
            long t0 = System.nanoTime();
            stopMusic();
            MediaPlayer next = new MediaPlayer(); music = next;
            next.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build());
            next.setDataSource(file.getPath()); next.setVolume(volume, volume); next.prepare();
            if (!suspended) next.start();
            midiStarts++;
            long prepMs = (System.nanoTime() - t0) / 1_000_000L;
            Log.i("MusicWorldTiming", "MIDI start #" + midiStarts + " ptr=0x" + Integer.toHexString(pointer) + " len=" + length + " prepareMs=" + prepMs);
        }
    }
    private void stopMusic() { if (music != null) { music.release(); music = null; } wasPlaying = false; }
    void background() {
        suspended = true; effects.autoPause();
        if (vibrator != null) vibrator.cancel();
        if (music != null && music.isPlaying()) { wasPlaying = true; music.pause(); }
    }
    void resume() {
        suspended = false; effects.autoResume();
        if (music != null && wasPlaying) { music.start(); wasPlaying = false; }
    }
    void close() { stopMusic(); effects.release(); }
}
