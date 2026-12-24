/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.Context;
import android.content.res.Configuration;
import android.util.TypedValue;
import android.view.ContextThemeWrapper;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = {28, 35})
public class SystemThemeTest {
    private Context themed(int nightMode, int style) {
        Context app = RuntimeEnvironment.getApplication();
        Configuration config = new Configuration(app.getResources().getConfiguration());
        config.uiMode = (config.uiMode & ~Configuration.UI_MODE_NIGHT_MASK) | nightMode;
        return new ContextThemeWrapper(app.createConfigurationContext(config), style);
    }

    private int attribute(Context context, int attribute) {
        TypedValue result = new TypedValue();
        assertTrue(context.getTheme().resolveAttribute(attribute, result, true));
        return result.data;
    }

    private void check(int mode, int referenceStyle, int surface) {
        Context app = themed(mode, R.style.Nonpareil);
        Context reference = themed(mode, referenceStyle);
        Context dialog = new AlertDialog.Builder(app).getContext();
        Context expectedDialog = new AlertDialog.Builder(reference).getContext();
        assertEquals(attribute(expectedDialog, android.R.attr.colorBackground),
                     attribute(dialog, android.R.attr.colorBackground));
        assertEquals(attribute(reference, android.R.attr.textColorPrimary),
                     attribute(app, android.R.attr.textColorPrimary));
        assertEquals(surface, app.getColor(R.color.tool_surface));
        assertEquals(0xff1e1e1e, attribute(app, android.R.attr.statusBarColor));
        assertEquals(0xff1e1e1e, attribute(app, android.R.attr.navigationBarColor));
    }

    @Test public void dayUsesShippedMaterialTheme() {
        check(Configuration.UI_MODE_NIGHT_NO, android.R.style.Theme_Material_Light_NoActionBar, 0xfffafaf8);
    }

    @Test public void nightUsesDarkMaterialTheme() {
        check(Configuration.UI_MODE_NIGHT_YES, android.R.style.Theme_Material_NoActionBar, 0xff242424);
    }
}
