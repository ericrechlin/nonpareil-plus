/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.lang.reflect.Method;
import java.util.*;

/** On Android, run by tests/android/test_android_instrumentation.py on
 *  an assigned emulator under the byte-restore envelope
 *  (build_printer_scroll_test.py builds this APK).
 *  The printer paper opens on the newest output and follows it
 *  while lines arrive unless the user has scrolled up, and a scroll
 *  rasterizes only the tiles it uncovers instead of the visible band again
 *  every few frames. Measured, on whatever build is installed: the frame
 *  times of flings over a long tape from its bottom and from its top, twice
 *  (the second pass covers the tiles the first made), in the ROM dots and
 *  in the HP printer font; and what one rasterization of the band the view
 *  used to make and of a tile costs on the device.
 *  The paper keeps its contents when a module is plugged in.
 *  Module changes go through the HP-41 Modules page; screenshots go to
 *  cache/printer-scroll. */
public final class PrinterScrollTest extends Android014Test {
    @Override public void waitForIdleSync() { runOnMainSync(() -> {}); }

    /** Printed lines on the tape: the roll's rows less its blank lead line, ten a line. */
    int lines() throws Exception {
        int[] n = {0};
        ui(() -> { int length = MainActivity.paper(h()).length; n[0] = length == 0 ? 0 : length / 1680 - 1; });
        return n[0];
    }

    /** The Printer page: {scroll, viewport height, roll height}. */
    int[] scrolled() throws Exception {
        int[] s = {0, 0, 0};
        ui(() -> {
            ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
            s[0] = pane.getScrollY();
            s[1] = pane.getHeight();
            s[2] = pane.getChildAt(0).getHeight();
        });
        return s;
    }

    boolean atBottom() throws Exception { int[] s = scrolled(); return s[0] >= s[2] - s[1] - 2; }

    /** Scroll the roll to an end: the newest output (its bottom) or the oldest. */
    void scrollTo(boolean bottom) throws Exception {
        ui(() -> {
            ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
            pane.scrollTo(0, bottom ? Math.max(0, pane.getChildAt(0).getHeight() - pane.getHeight()) : 0);
        });
        awaitTiles();
    }

    /** Wait until every tile in view is rasterized (a build that defers some
     *  to the frames that follow a fast scroll), or 6 s at most. */
    void awaitTiles() throws Exception {
        for (int i = 0; i < 150; i++) {
            boolean[] done = {true};
            ui(() -> {
                try {
                    ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
                    View image = (View) field(pane, "image");
                    Map<Integer, Bitmap> tiles = (Map<Integer, Bitmap>) field(image, "tiles");
                    int rows = ((int[]) field(image, "dots")).length / 168;
                    double tilePx = 10 * image.getWidth() / 168.0;
                    int scroll = Math.max(0, pane.getScrollY());
                    for (int t = (int) Math.floor(scroll / tilePx), last = (int) Math.floor((scroll + pane.getHeight() - 1) / tilePx); t <= last && t * 10 < rows; t++)
                        if (!tiles.containsKey(t)) done[0] = false;
                } catch (NoSuchFieldException older) {
                    done[0] = true;   // a band, rasterized in the draw it is drawn in
                } catch (Exception problem) { throw new RuntimeException(problem); }
            });
            if (done[0]) return;
            Thread.sleep(40);
        }
    }

    /** The paper view's state, for a diagnosis: its scroll and size, the tape
     *  and the tiles it holds, and what a software draw of what is in view
     *  holds (so a blank screen is placed: in the view's tiles or between
     *  them and the screen). */
    String paperState() throws Exception {
        String[] out = {""};
        ui(() -> {
            try {
                ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
                View image = (View) field(pane, "image");
                StringBuilder s = new StringBuilder();
                s.append("scroll ").append(pane.getScrollY()).append(", view ").append(image.getWidth()).append('x').append(image.getHeight())
                    .append(" top ").append(image.getTop()).append(" visibility ").append(image.getVisibility()).append(", pane height ").append(pane.getHeight());
                s.append(", tape rows ").append(((int[]) field(image, "dots")).length / 168);
                try {
                    Map<Integer, Bitmap> tiles = (Map<Integer, Bitmap>) field(image, "tiles");
                    s.append(", tiles ").append(tiles.size());
                    if (!tiles.isEmpty()) s.append(" (").append(Collections.min(tiles.keySet())).append("..").append(Collections.max(tiles.keySet())).append(')');
                    s.append(", held px ").append(field(image, "held"));
                } catch (NoSuchFieldException older) { s.append(", one band"); }
                Bitmap software = Bitmap.createBitmap(image.getWidth(), Math.min(pane.getHeight(), image.getHeight()), Bitmap.Config.ARGB_8888);
                Canvas canvas = new Canvas(software);
                canvas.translate(0, -pane.getScrollY());
                image.draw(canvas);
                int[] px = new int[software.getWidth() * software.getHeight()];
                software.getPixels(px, 0, software.getWidth(), 0, 0, software.getWidth(), software.getHeight());
                software.recycle();
                int paper = 0, ink = 0;
                for (int p : px) { if ((p & 0xffffff) >= 0xf0f0f0) paper++; else if ((p & 0xffffff) < 0x808080) ink++; }
                s.append("; a software draw of what is in view: ").append(paper).append(" paper px, ").append(ink).append(" ink px");
                out[0] = s.toString();
            } catch (Exception problem) { throw new RuntimeException(problem); }
        });
        return out[0];
    }

    /** That the screen shows the tape where the Printer page is scrolled to,
     *  in the ROM dots: on screen, every dot row of the tape in view is a
     *  band with ink where the tape's row has a dot and paper where it has
     *  none, the ink starting at the tape's first dot's column. So whichever
     *  tiles are in view, each is drawn at its place on the roll. */
    void showsTape(String where) throws Exception {
        awaitTiles();
        Thread.sleep(150);
        Bitmap screen = getUiAutomation().takeScreenshot();
        check(screen != null, "screenshot");
        int screenWidth = screen.getWidth();
        int[] pixels = new int[screenWidth * screen.getHeight()];
        screen.getPixels(pixels, 0, screenWidth, 0, 0, screenWidth, screen.getHeight());
        screen.recycle();
        int[] view = new int[6];   // left and top of the roll on screen, its width; the pane's top, height and scroll
        int[][] held = {null};
        ui(() -> {
            ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
            View image = (View) field(pane, "image");
            int[] at = new int[2];
            pane.getLocationOnScreen(at);
            view[0] = at[0] + image.getLeft();
            view[1] = at[1] + image.getTop() - pane.getScrollY();
            view[2] = image.getWidth();
            view[3] = at[1];
            view[4] = Math.min(pane.getHeight(), image.getHeight());
            view[5] = pane.getScrollY();
            held[0] = MainActivity.paper(h());
        });
        int[] sheet = held[0];
        double pitch = view[2] / 168.0;
        int top = Math.max(view[3], view[1]), bottom = Math.min(view[3] + view[4], (int) Math.round(sheet.length / 168 * pitch) + view[1]);
        int rows = 0, mismatches = 0, offColumn = 0, hidden = 0;
        long notPaper = 0, blankPixels = 0;
        for (int row = (int) Math.floor((top - view[1]) / pitch); row * pitch + view[1] < bottom && row < sheet.length / 168; row++) {
            int bandTop = view[1] + (int) Math.round(row * pitch), bandBottom = view[1] + (int) Math.round((row + 1) * pitch);
            if (bandTop + 1 < top || bandBottom - 1 > bottom) { hidden++; continue; }
            rows++;
            boolean ink = false;
            int firstDot = 168;
            for (int x = 0; x < 168; x++) if (sheet[row * 168 + x] == 0xff000000) { ink = true; firstDot = Math.min(firstDot, x); }
            int left = -1;
            for (int y = bandTop + 1; y < bandBottom - 1; y++)
                for (int x = view[0]; x < view[0] + view[2]; x++) {
                    int p = pixels[y * screenWidth + x];
                    if (Math.max((p >> 16) & 255, Math.max((p >> 8) & 255, p & 255)) < 0x80) { if (left < 0 || x < left) left = x; }
                    else if (!ink) { blankPixels++; if ((p & 0xffffff) < 0xc8c8c8) notPaper++; }
                }
            if (ink != (left >= 0)) mismatches++;
            else if (ink && Math.abs(left - (view[0] + firstDot * pitch)) > pitch) offColumn++;
        }
        String state = paperState();
        log(where + ": " + rows + " tape rows in view; " + mismatches + " ink/paper mismatches, first-ink column off in " + offColumn + ", not paper on " + notPaper + " of " + blankPixels
            + " blank-row px, rows cut by the pane's edge " + hidden + "; " + state);
        check(hidden <= 2 && rows * 5 >= (int) ((bottom - top) / pitch) * 4 && mismatches * 100 <= rows && offColumn == 0 && notPaper * 200 <= blankPixels,
            where + ": the screen shows the tape's rows in place");
    }

    /** Key presses through the core until the tape holds `wanted` lines: with
     *  the 82143A in TRACE mode each one prints a line (Android014Test.issue28). */
    void printTo(int wanted) throws Exception {
        for (int i = 0; i < wanted * 6 && lines() < wanted; i++) {
            ui(() -> MainActivity.key(h(), 13, true));
            Thread.sleep(30);
            ui(() -> MainActivity.key(h(), 13, false));
            Thread.sleep(60);
        }
        check(lines() >= wanted, "the tape holds " + wanted + " lines (" + lines() + ")");
    }

    /** A fling of the Printer page (px/s; negative moves up the roll), left to come to rest. */
    void fling(int velocity) throws Exception {
        ui(() -> ((ScrollView) field(activity, "pagerPrinter")).fling(velocity));
        int last = -1, still = 0;
        for (int i = 0; i < 600 && still < 12; i++) {
            Thread.sleep(40);
            int y = scrolled()[0];
            still = y == last ? still + 1 : 0;
            last = y;
        }
        awaitTiles();
    }

    /** The activity's frames while it listens (Window.FrameMetrics): each frame's total duration, and the UI thread's draw. */
    final class Frames implements Window.OnFrameMetricsAvailableListener {
        final HandlerThread thread = new HandlerThread("issue29-frames");
        final ArrayList<Long> total = new ArrayList<>(), draw = new ArrayList<>();
        Window window;

        void start() throws Exception {
            thread.start();
            ui(() -> { window = activity.getWindow(); window.addOnFrameMetricsAvailableListener(Frames.this, new Handler(thread.getLooper())); });
        }

        @Override public void onFrameMetricsAvailable(Window w, FrameMetrics metrics, int dropping) {
            synchronized (total) {
                total.add(metrics.getMetric(FrameMetrics.TOTAL_DURATION));
                draw.add(metrics.getMetric(FrameMetrics.DRAW_DURATION));
            }
        }

        String stop() throws Exception {
            ui(() -> window.removeOnFrameMetricsAvailableListener(Frames.this));
            thread.quitSafely();
            thread.join(2000);
            synchronized (total) {
                ArrayList<Long> t = new ArrayList<>(total), d = new ArrayList<>(draw);
                if (t.isEmpty()) return "no frames";
                Collections.sort(t);
                Collections.sort(d);
                int slow16 = 0, slow50 = 0, slow100 = 0;
                double sum = 0;
                for (long ns : t) {
                    sum += ns;
                    if (ns > 16_700_000L) slow16++;
                    if (ns > 50_000_000L) slow50++;
                    if (ns > 100_000_000L) slow100++;
                }
                return String.format(Locale.ROOT,
                    "frames=%d, total ms mean %.1f, median %.1f, p95 %.1f, max %.1f; over 16.7 ms %d, over 50 ms %d, over 100 ms %d; UI draw max %.1f ms",
                    t.size(), sum / t.size() / 1e6, t.get(t.size() / 2) / 1e6, t.get((int) Math.round(0.95 * (t.size() - 1))) / 1e6,
                    t.get(t.size() - 1) / 1e6, slow16, slow50, slow100, d.get(d.size() - 1) / 1e6);
            }
        }
    }

    /** One fling, alone in its frame report. */
    String timed(String style, String what, int velocity) throws Exception {
        Frames frames = new Frames();
        frames.start();
        Thread.sleep(250);
        fling(velocity);
        String report = style + ", " + what + ": " + frames.stop();
        log(report);
        return report;
    }

    /** Fling the roll up from its bottom three times and down from its top
     *  three times, the same way on every build; a second pass then covers
     *  what the first rasterized. */
    void flingTimes(String style) throws Exception {
        for (int pass = 1; pass <= 2; pass++)
            for (int i = 1; i <= 3; i++) {
                scrollTo(true);
                timed(style, "pass " + pass + ", fling up " + i, -8000);
            }
        for (int pass = 1; pass <= 2; pass++)
            for (int i = 1; i <= 3; i++) {
                scrollTo(false);
                if (style.equals("ROM dots") && pass == 1 && i == 1) showsTape("The oldest lines, at the top of the roll");
                timed(style, "pass " + pass + ", fling down " + i, 8000);
            }
    }

    /** PaperFont.band as this build has it: with the supersampling given (a
     *  build that renders tiles takes it from the image they belong to), or
     *  by its own rule on the image it renders (the band it replaces). */
    Bitmap fontBand(int[] text, int width, int full, float pitch, double first, int samples) {
        try {
            Method band = PaperFont.class.getDeclaredMethod("band", Context.class, int[].class, int.class, int.class,
                float.class, float.class, double.class, int.class);
            band.setAccessible(true);
            return (Bitmap) band.invoke(null, activity, text, width, full, pitch, pitch, first, samples);
        } catch (NoSuchMethodException older) {
            try {
                Method band = PaperFont.class.getDeclaredMethod("band", Context.class, int[].class, int.class, int.class,
                    float.class, float.class, double.class);
                band.setAccessible(true);
                return (Bitmap) band.invoke(null, activity, text, width, full, pitch, pitch, first);
            } catch (ReflectiveOperationException problem) { throw new RuntimeException(problem); }
        } catch (ReflectiveOperationException problem) { throw new RuntimeException(problem); }
    }

    /** PaperFont.samples as this build has it (the rule it applies to an image of width x full). */
    static int fontSamples(int width, int full) {
        try {
            Method samples = PaperFont.class.getDeclaredMethod("samples", int.class, int.class);
            samples.setAccessible(true);
            return (Integer) samples.invoke(null, width, full);
        } catch (NoSuchMethodException older) {
            int s = 8;
            while (s > 2 && (double) width * full * s * s > 8e6) s--;
            return s;
        } catch (ReflectiveOperationException problem) {
            throw new RuntimeException(problem);
        }
    }

    /** Whether this build's PaperFont takes the supersampling (it renders
     *  the roll in tiles, with the whole viewport's). */
    static final boolean TILES;
    static {
        boolean tiles;
        try { PaperFont.class.getDeclaredMethod("samples", int.class, int.class); tiles = true; }
        catch (NoSuchMethodException older) { tiles = false; }
        TILES = tiles;
    }

    /** What one rasterization costs on this device, the median of five: of
     *  the band the view used to make for this viewport (the viewport, a
     *  line's margin and 128 px more above and below) and of a tile, one
     *  printed line. The dots by scalePaper, then the HP printer
     *  font's ink over the cells it draws (PaperFont.band), supersampled as
     *  the band's own size gives. */
    void rasterCosts(String style, boolean font) throws Exception {
        long[][] ms = new long[2][2];
        int[] size = new int[2];
        int[] supersampling = new int[2];
        ui(() -> {
            try {
                ScrollView pane = (ScrollView) field(activity, "pagerPrinter");
                View image = (View) field(pane, "image");
                int width = image.getWidth(), viewport = pane.getHeight();
                double pitch = width / 168.0;
                int[] tape = MainActivity.paper(h()), text = MainActivity.paperText(h());
                int rows = tape.length / 168;
                int[] dots = tape.clone();
                if (text != null) PaperCells.withoutFontCells(dots, rows, text, Color.WHITE);
                Method scale = MainActivity.class.getDeclaredMethod("scalePaper", int[].class, int.class, Bitmap.class);
                scale.setAccessible(true);
                Paint ink = new Paint();
                ink.setColor(Color.BLACK);
                int margin = (int) Math.ceil(10 * pitch);
                size[0] = viewport + 2 * (margin + 128);
                size[1] = (int) Math.round(10 * pitch);
                for (int shape = 0; shape < 2; shape++) {
                    int height = size[shape], first = (int) Math.max(0, (rows * pitch - height) / 2);
                    supersampling[shape] = shape == 1 && TILES ? supersampling[0] : fontSamples(width, height);
                    ArrayList<Long> dotsMs = new ArrayList<>(), allMs = new ArrayList<>();
                    for (int i = 0; i < 5; i++) {
                        long t0 = System.nanoTime();
                        Bitmap b = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
                        check((Boolean) scale.invoke(null, dots, first, b), "scalePaper");
                        long t1 = System.nanoTime();
                        if (font && text != null) {
                            Bitmap layer = fontBand(text, width, height + (shape == 1 ? 2 : 0), (float) pitch, first / pitch, supersampling[shape]);
                            if (layer != null) { new Canvas(b).drawBitmap(layer, new Rect(0, 0, width, height), new Rect(0, 0, width, height), ink); layer.recycle(); }
                        }
                        allMs.add(System.nanoTime() - t0);
                        dotsMs.add(t1 - t0);
                        b.recycle();
                    }
                    Collections.sort(dotsMs);
                    Collections.sort(allMs);
                    ms[shape][0] = dotsMs.get(2);
                    ms[shape][1] = allMs.get(2);
                }
            } catch (Exception problem) { throw new RuntimeException(problem); }
        });
        log(style + ": one rasterization (median of 5), font supersampling " + supersampling[0] + ": band " + size[0] + " px: dots "
            + ms[0][0] / 1e6 + " ms, with the font " + ms[0][1] / 1e6 + " ms; tile " + size[1] + " px, supersampling " + supersampling[1]
            + ": dots " + ms[1][0] / 1e6 + " ms, with the font " + ms[1][1] / 1e6 + " ms");
    }

    /** Choose a module for a port on the HP-41 Modules page and load it. */
    void plug(int port, String name) throws Exception {
        ui(() -> {
            HP41Modules panel = (HP41Modules) field(activity, "modules");
            int at = choiceNames(panel, port).indexOf(name);
            check(at > 0, name + " is offered for port " + port);
            panel.choices[port - 1].setSelection(at);
            panel.load[port - 1].performClick();
        });
        settle();
        ui(() -> check(name.contentEquals(((HP41Modules) field(activity, "modules")).labels[port - 1].getText()), name + " is in port " + port));
    }

    /** Print, plug in a module, and the paper is unchanged: the tape itself, and what the view shows of it. */
    void keptAcrossModule() throws Exception {
        int[] before = MainActivity.paper(h());
        int modules = toolId("HP-41 modules");
        int[] where = scrolled();
        ui(() -> call("showPage", new Class[]{int.class}, modules));
        settle();
        plug(2, "HP 82182A Time Module");
        check(Arrays.equals(before, MainActivity.paper(h())),
            "367: the paper keeps its " + (before.length / 1680 - 1) + " lines when a module is plugged in");
        ui(() -> call("showPage", new Class[]{int.class}, MainActivity.PANE_PRINTER));
        settle();
        check(sheetInk()[1] > 0, "367: the paper is still drawn");
        check(Arrays.equals(where, scrolled()), "367: the view is where the user left it (" + Arrays.toString(where) + " -> " + Arrays.toString(scrolled()) + ")");
        shot("issue29-paper-after-module");
        log("PASS 367: " + (before.length / 1680 - 1) + " printed lines, unchanged byte for byte after the Time module was plugged into port 2; the view shows them where it was");
    }

    /** The view opens on the newest output and follows it, unless the user has scrolled up. */
    void follows() throws Exception {
        int printed = lines();
        check(atBottom(), "366: the paper opens on the newest output (scrolled " + scrolled()[0] + " of " + (scrolled()[2] - scrolled()[1]) + " px)");
        showsTape("The newest lines, at the bottom of the roll");
        shot("issue29-paper-bottom");
        printTo(printed + 3);
        settle();
        check(lines() == printed + 3 && atBottom(), "366: new output is followed at the bottom (scrolled " + scrolled()[0] + " of " + (scrolled()[2] - scrolled()[1]) + " px)");
        fling(-3000);
        check(!atBottom(), "366: scrolled up the roll");
        showsTape("Scrolled up the roll");
        int scrolledUp = scrolled()[0];
        printTo(printed + 6);
        settle();
        check(Math.abs(scrolled()[0] - scrolledUp) <= 2, "366: scrolled up, new output does not move the view (" + scrolledUp + " -> " + scrolled()[0] + ")");
        shot("issue29-paper-scrolled-up");
        for (int i = 0; i < 6 && !atBottom(); i++) fling(12000);
        check(atBottom(), "366: back at the bottom");
        int bottom = scrolled()[0];
        printTo(printed + 9);
        settle();
        check(scrolled()[0] > bottom && atBottom(), "366: at the bottom again, new output is followed (" + bottom + " -> " + scrolled()[0] + ")");
        shot("issue29-paper-following");
        log("PASS 366: the paper opens on the newest output, follows new lines, stays put once scrolled up (" + lines() + " lines)");
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            activity = (MainActivity) startActivitySync(new Intent(getTargetContext(), MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            ready();
            output = new File(activity.getCacheDir(), "printer-scroll");
            check(output.mkdir() || output.isDirectory(), "create evidence folder");
            ensureFocus("calculator ready");
            activity.getPreferences(0).edit().putBoolean(MainActivity.PAPER_FONT_41, false).commit();
            startPage0("41cv");
            int modules = toolId("HP-41 modules");
            ui(() -> call("showPage", new Class[]{int.class}, modules));
            settle();
            plug(1, "HP 82143A Printer");
            ui(() -> {
                call("showPage", new Class[]{int.class}, 0);
                check(MainActivity.printerMode(h(), 1) == 1, "82143A in TRACE mode");
                MainActivity.setSpeed(h(), 4);
                MainActivity.clearPaper(h());
            });
            settle();
            printTo(240);
            long started = SystemClock.uptimeMillis();
            ui(() -> call("showPage", new Class[]{int.class}, MainActivity.PANE_PRINTER));
            settle();
            log("Printer page opened on " + lines() + " lines in " + (SystemClock.uptimeMillis() - started) + " ms; roll " + scrolled()[2] + " px in a " + scrolled()[1] + " px viewport");
            showsTape("The Printer page as opened");
            rasterCosts("ROM dots", false);
            flingTimes("ROM dots");
            menu(59, "Printer paper font");
            settle();
            ui(() -> {
                check(activity.paperFontOn(), "the HP printer font is on");
                call("showPage", new Class[]{int.class}, MainActivity.PANE_PRINTER);
            });
            settle();
            rasterCosts("HP printer font", true);
            flingTimes("HP printer font");
            menu(59, "Printer paper font");
            settle();
            ui(() -> {
                check(!activity.paperFontOn(), "the HP printer font is off again");
                call("showPage", new Class[]{int.class}, MainActivity.PANE_PRINTER);
            });
            settle();
            scrollTo(true);
            keptAcrossModule();
            follows();
            result.putString("stream", log + "ISSUE 29 ANDROID CHECKS PASS\n");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable problem) {
            StringWriter trace = new StringWriter();
            problem.printStackTrace(new PrintWriter(trace));
            try { if (output != null) shot("failure"); } catch (Throwable ignored) {}
            result.putString("stream", log + trace.toString());
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
