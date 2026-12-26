/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import static org.junit.Assert.*;

import android.app.AlertDialog;
import android.graphics.Bitmap;
import android.graphics.RectF;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.concurrent.TimeUnit;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.Shadows;
import org.robolectric.android.controller.ActivityController;
import org.robolectric.annotation.Config;
import org.robolectric.fakes.RoboMenuItem;
import org.robolectric.shadows.ShadowAlertDialog;
import org.robolectric.util.ReflectionHelpers;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 28)
public class PrinterTearTest {
    private View roll(View view) {
        if ("Printer paper".equals(view.getContentDescription())) return view;
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup)view;
            for (int i = 0; i < group.getChildCount(); i++) {
                View result = roll(group.getChildAt(i));
                if (result != null) return result;
            }
        }
        return null;
    }

    private void answer(int button) {
        AlertDialog dialog = ShadowAlertDialog.getLatestAlertDialog();
        assertTrue(dialog.isShowing());
        assertEquals("Tear off the printed paper?", Shadows.shadowOf(dialog).getMessage());
        assertTrue(dialog.getButton(button).performClick());
        Shadows.shadowOf(Looper.getMainLooper()).idleFor(200, TimeUnit.MILLISECONDS);
        assertFalse(dialog.isShowing());
    }

    // The lowest point of the face where a tap lands on printed paper, as the view tests it.
    // Faces with a moving printhead draw their own paper, so paperRect() is null there.
    private static int[] printedSpot(long h) {
        int w = MainActivity.width(h), ht = MainActivity.height(h);
        for (int y = ht - 1; y >= 0; y -= 2)
            for (int x = 0; x < w; x += 2)
                if (MainActivity.printedPaperAt(h, x, y)) return new int[]{x, y};
        return null;
    }

    private void check(String model) throws Exception {
        ActivityController<MainActivity> controller = ActivitySessionTest.prepared(model);
        MainActivity activity = controller.get();
        byte[] saved = new byte[168];
        Arrays.fill(saved, (byte)42);
        Files.write(activity.getFilesDir().toPath().resolve(model + ".paper"), saved);
        controller.create().start();
        long h = activity.registerHandle();
        int[] original = MainActivity.paper(h);
        assertTrue(original.length > 0);
        // The core draws a moving printhead's paper in the ink and font paperStyle
        // sets; the font comes from Java through a JNI callback made inside render().
        PaperFont.available(activity);   // loads the font, as the view does before paperStyle
        MainActivity.paperStyle(h, true, true);
        MainActivity.render(h, Bitmap.createBitmap(MainActivity.width(h), MainActivity.height(h),
                                                   Bitmap.Config.ARGB_8888));
        assertArrayEquals(original, MainActivity.paper(h));

        // Map the view to the native raster at 1:1 for a tap on the printed paper.
        View face = ReflectionHelpers.getField(activity, "view");
        RectF dst = ReflectionHelpers.getField(face, "dst");
        dst.set(0, 0, MainActivity.width(h), MainActivity.height(h));
        int[] spot = printedSpot(h);
        assertNotNull("no printed paper on the face", spot);
        for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
            MotionEvent event = MotionEvent.obtain(0, 1, action, spot[0], spot[1], 0);
            face.dispatchTouchEvent(event);
            event.recycle();
        }
        answer(AlertDialog.BUTTON_NEGATIVE);
        assertArrayEquals(original, MainActivity.paper(h));

        activity.onOptionsItemSelected(new RoboMenuItem(10));
        answer(AlertDialog.BUTTON_NEGATIVE);
        assertArrayEquals(original, MainActivity.paper(h));

        activity.onOptionsItemSelected(new RoboMenuItem(9));
        View image = roll(activity.getWindow().getDecorView());
        if (image == null) {
            AlertDialog pane = ShadowAlertDialog.getLatestAlertDialog();
            image = roll(pane.getWindow().getDecorView());
        }
        assertNotNull(image);
        assertTrue(image.performClick());
        answer(AlertDialog.BUTTON_POSITIVE);
        assertEquals(0, MainActivity.paper(h).length);
        assertEquals(View.GONE, image.getVisibility());
        controller.stop().destroy();
    }

    @Test public void failedRestoreKeepsOriginalPaper() throws Exception {
        ActivityController<MainActivity> controller = ActivitySessionTest.prepared("97");
        java.io.File dir = controller.get().getFilesDir();
        byte[] torn = new byte[169];
        Arrays.fill(torn, (byte)42);
        Files.write(dir.toPath().resolve("97.paper"), torn);
        controller.create().start().resume().pause();
        assertArrayEquals(torn, Files.readAllBytes(dir.toPath().resolve("97.paper")));
        controller.resume();
        byte[] fresh = new byte[168];
        Arrays.fill(fresh, (byte)23);
        java.nio.file.Path next = Files.write(dir.toPath().resolve("next"), fresh);
        boolean loaded = ReflectionHelpers.callStaticMethod(MainActivity.class, "paperFile",
                ReflectionHelpers.ClassParameter.from(long.class, controller.get().registerHandle()),
                ReflectionHelpers.ClassParameter.from(String.class, next.toString()),
                ReflectionHelpers.ClassParameter.from(boolean.class, false));
        assertTrue(loaded);
        controller.pause().stop().destroy();
        assertArrayEquals(fresh, Files.readAllBytes(dir.toPath().resolve("97.paper")));
        for (java.io.File f : dir.listFiles())
            if (f.isFile() && f.length() == torn.length && Arrays.equals(torn, Files.readAllBytes(f.toPath()))) return;
        fail("The refused paper was lost on pause");
    }

    @Test public void hp10() throws Exception { check("10"); }
    @Test public void hp19c() throws Exception { check("19c"); }
    @Test public void hp91() throws Exception { check("91"); }
    @Test public void hp92() throws Exception { check("92"); }
    @Test public void hp95c() throws Exception { check("95c"); }
    @Test public void hp97() throws Exception { check("97"); }
}
