package world.music.recreation;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.View;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.security.MessageDigest;

/**
 * Presenta el framebuffer original y traduce los eventos Android al ejecutable.
 * Choreographer controla los ticks WISE; onDraw únicamente presenta los píxeles.
 * FULL/ORIG comparten la misma transformación de dibujo y entrada táctil.
 */
final class NativeGameView extends View {
    private static final String PREFS_NAME = "music_world_ui";
    private static final String KEY_FULLSCREEN_STRETCH = "fullscreen_stretch";
    private final Paint paint = new Paint();
    private final Paint overlayFillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint overlayStrokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint overlayTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint versionTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF drawRect = new RectF();
    private final RectF toggleRect = new RectF();
    private final int[] pixels = new int[240 * 378];
    private final Bitmap image = Bitmap.createBitmap(240, 378, Bitmap.Config.ARGB_8888);
    // Cadencia WISE utilizada por el firmware GS290: 50 ms, mediante un evento
    // de un solo bit (MPEH.fls, WiseApp_Task_Wise.c @ 0x46db7792).
    // Un repintado de Android no implica un tick adicional del motor original.
    private static final long WISE_TIMER_MS = 50L;
    private static final long WISE_TIMER_NANOS = WISE_TIMER_MS * 1_000_000L;
    private static final long WISE_VSYNC_SNAP_NANOS = WISE_TIMER_NANOS - 2_000_000L;
    final NativeAudio audio;
    private final SharedPreferences prefs;
    private final String versionLabel;
    private final float density;
    private boolean suspended, initialized;
    private boolean fullscreenStretch;
    private boolean togglePressed;
    private int currentScene = -1;
    private long lastWiseTickNanos;
    private final Choreographer.FrameCallback frameCallback;
    private String error = "";
    private float scaleX, scaleY, left, top;

    NativeGameView(Context context) {
        super(context); setFocusable(true);
        audio = new NativeAudio(context);
        prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        fullscreenStretch = prefs.getBoolean(KEY_FULLSCREEN_STRETCH, true);
        density = context.getResources().getDisplayMetrics().density;
        versionLabel = resolveVersionLabel(context);
        overlayFillPaint.setStyle(Paint.Style.FILL);
        overlayFillPaint.setColor(Color.argb(150, 14, 16, 28));
        overlayStrokePaint.setStyle(Paint.Style.STROKE);
        overlayStrokePaint.setStrokeWidth(Math.max(1f, density));
        overlayStrokePaint.setColor(Color.argb(140, 255, 255, 255));
        overlayTextPaint.setColor(Color.argb(235, 255, 255, 255));
        overlayTextPaint.setTextAlign(Paint.Align.CENTER);
        overlayTextPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
        overlayTextPaint.setTextSize(11f * density);
        versionTextPaint.setColor(Color.argb(205, 255, 255, 255));
        versionTextPaint.setTextAlign(Paint.Align.RIGHT);
        versionTextPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.NORMAL));
        versionTextPaint.setTextSize(10.5f * density);
        versionTextPaint.setShadowLayer(2f * density, 0f, density, Color.argb(200, 0, 0, 0));
        frameCallback = new Choreographer.FrameCallback() {
            @Override public void doFrame(long frameTimeNanos) {
                if (!initialized || suspended) return;
                Choreographer.getInstance().postFrameCallback(this);
                if (lastWiseTickNanos == 0L) {
                    lastWiseTickNanos = frameTimeNanos;
                    NativeBridge.stepWiseTick();
                    audio.dispatch();
                    invalidate();
                    return;
                }
                long sinceTick = frameTimeNanos - lastWiseTickNanos;
                if (sinceTick >= WISE_VSYNC_SNAP_NANOS) {
                    lastWiseTickNanos += WISE_TIMER_NANOS;
                    // Un bloqueo no acumula una ráfaga de ticks: el evento WISE
                    // pendiente representa una sola señal, no un contador.
                    if (frameTimeNanos - lastWiseTickNanos >= WISE_TIMER_NANOS) {
                        lastWiseTickNanos = frameTimeNanos;
                    }
                    NativeBridge.stepWiseTick();
                    audio.dispatch();
                    invalidate();
                }
            }
        };
        // El cargador contiene offsets específicos de esta imagen. Verificarla
        // antes de JNI evita interpretar otro binario con esas direcciones.
        try (InputStream in = context.getAssets().open("original/MusicWorld.decoded.pxo"); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[16384]; int count;
            while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
            byte[] bytes = out.toByteArray();
            byte[] digest = MessageDigest.getInstance("SHA-256").digest(bytes);
            StringBuilder hash = new StringBuilder(); for (byte b : digest) hash.append(String.format("%02x", b & 255));
            if (!hash.toString().equals("8c197796addd4d73e1f628c4304649f324c604355d5de776784e416a37d39281")) throw new IllegalStateException("Original resource hash mismatch");
            NativeBridge.boot(bytes, context.getFilesDir().getAbsolutePath());
            initialized = true; lastWiseTickNanos = 0L;
        } catch (Exception | LinkageError failure) { error = failure.toString(); }
    }
    private static String resolveVersionLabel(Context context) {
        try {
            PackageInfo info = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            if (info.versionName != null && !info.versionName.isEmpty()) return "v" + info.versionName;
        } catch (Exception ignored) { }
        return "v1.0.0";
    }
    private boolean isMenuOverlayVisible() {
        // Los controles Android se limitan al título y al menú principal.
        return currentScene == 1 || currentScene == 2;
    }
    @Override protected void onDraw(Canvas canvas) {
        canvas.drawColor(Color.BLACK);
        if (!initialized) {
            paint.setColor(Color.WHITE); paint.setTextSize(32); canvas.drawText("Music World: " + error, 20, 80, paint); return;
        }
        int[] st = NativeBridge.state();
        currentScene = st[0];
        if (!suspended && st[5] != 0) { ((android.app.Activity)getContext()).finish(); return; }
        NativeBridge.pixels(pixels); image.setPixels(pixels, 0, 240, 0, 0, 240, 378);
        int w = getWidth(), h = getHeight();
        if (fullscreenStretch) {
            scaleX = w / 240f;
            scaleY = h / 378f;
            left = 0f;
            top = 0f;
        } else {
            float fit = Math.min(w / 240f, h / 378f);
            scaleX = fit;
            scaleY = fit;
            left = (w - 240f * fit) / 2f;
            top = (h - 378f * fit) / 2f;
        }
        drawRect.set(left, top, left + 240f * scaleX, top + 378f * scaleY);
        paint.setFilterBitmap(false);
        canvas.drawBitmap(image, null, drawRect, paint);
        if (isMenuOverlayVisible()) {
            drawMenuOverlay(canvas, w, h);
        } else {
            toggleRect.setEmpty();
        }
    }
    private void drawMenuOverlay(Canvas canvas, int w, int h) {
        float marginRight = 14f * density;
        float marginBottom = 20f * density;
        float pillW = 68f * density;
        float pillH = 26f * density;
        float gap = 6f * density;
        Paint.FontMetrics vfm = versionTextPaint.getFontMetrics();
        float versionH = vfm.descent - vfm.ascent;
        float versionBaselineY = h - marginBottom - vfm.descent;
        float pillBottom = versionBaselineY + vfm.ascent - gap;
        toggleRect.set(w - marginRight - pillW, pillBottom - pillH, w - marginRight, pillBottom);
        float radius = pillH / 2f;
        overlayFillPaint.setColor(togglePressed ? Color.argb(200, 48, 52, 86) : Color.argb(145, 14, 16, 28));
        canvas.drawRoundRect(toggleRect, radius, radius, overlayFillPaint);
        canvas.drawRoundRect(toggleRect, radius, radius, overlayStrokePaint);
        Paint.FontMetrics pfm = overlayTextPaint.getFontMetrics();
        float labelY = toggleRect.centerY() - (pfm.ascent + pfm.descent) / 2f;
        canvas.drawText(fullscreenStretch ? "FULL" : "ORIG", toggleRect.centerX(), labelY, overlayTextPaint);
        canvas.drawText(versionLabel, w - marginRight, versionBaselineY, versionTextPaint);
    }
    @Override public boolean onTouchEvent(MotionEvent event) {
        if (!initialized || suspended || scaleX == 0 || scaleY == 0) return true;
        int action = event.getActionMasked();
        if (isMenuOverlayVisible() && !toggleRect.isEmpty()) {
            float pad = 8f * density;
            boolean inToggle = event.getX() >= toggleRect.left - pad && event.getX() <= toggleRect.right + pad
                && event.getY() >= toggleRect.top - pad && event.getY() <= toggleRect.bottom + pad;
            if (action == MotionEvent.ACTION_DOWN && inToggle) {
                togglePressed = true;
                invalidate();
                return true;
            }
            if (togglePressed) {
                if (action == MotionEvent.ACTION_UP) {
                    togglePressed = false;
                    if (inToggle) {
                        fullscreenStretch = !fullscreenStretch;
                        prefs.edit().putBoolean(KEY_FULLSCREEN_STRETCH, fullscreenStretch).apply();
                    }
                    invalidate();
                    return true;
                }
                if (action == MotionEvent.ACTION_CANCEL) {
                    togglePressed = false;
                    invalidate();
                    return true;
                }
                return true;
            }
        }
        // Inversa exacta del rectángulo de presentación: también cubre FULL,
        // donde ancho y alto pueden utilizar escalas distintas.
        int x = Math.round((event.getX() - left) / scaleX), y = Math.round((event.getY() - top) / scaleY);
        if (x < 0 || x >= 240 || y < 0 || y >= 378) return true;
        if (action == MotionEvent.ACTION_DOWN) NativeBridge.touch(0, x, y);
        else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) NativeBridge.touch(1, x, y);
        else if (action == MotionEvent.ACTION_MOVE) NativeBridge.touch(2, x, y);
        audio.dispatch(); invalidate(); return true;
    }
    /** Suspende entrada, callbacks, reloj y salida de audio como una unidad. */
    void background() {
        suspended = true;
        lastWiseTickNanos = 0L;
        Choreographer.getInstance().removeFrameCallback(frameCallback);
        if (initialized) NativeBridge.setPaused(true);
        audio.background();
    }
    /** Reancla el tiempo y registra una sola cadena de callbacks VSYNC. */
    void resume() {
        suspended = false;
        lastWiseTickNanos = 0L;
        if (initialized) NativeBridge.setPaused(false);
        audio.resume();
        Choreographer.getInstance().removeFrameCallback(frameCallback);
        Choreographer.getInstance().postFrameCallback(frameCallback);
        invalidate();
    }
    void back() { if (initialized) { NativeBridge.touch(0, 16, 360); NativeBridge.touch(1, 16, 360); audio.dispatch(); invalidate(); } }
    void close() { suspended = true; lastWiseTickNanos = 0L; Choreographer.getInstance().removeFrameCallback(frameCallback); if (initialized) NativeBridge.setPaused(true); audio.close(); }
}
