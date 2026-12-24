/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.test;

import android.os.Environment;
import com.android.uiautomator.core.Configurator;
import com.android.uiautomator.testrunner.UiAutomatorTestCase;
import java.io.File;

/** Optional shell test helper: avoids the default ten-second idle wait. */
public final class FastDump extends UiAutomatorTestCase {
 public void testDump() throws Exception {
  Configurator.getInstance().setWaitForIdleTimeout(500).setWaitForSelectorTimeout(500);
  String name=getParams().getString("output");
  if(name==null)name="np-layout-ui.xml";
  assertTrue("Use a plain output filename",name.matches("[A-Za-z0-9_.-]+")&&!name.equals(".")&&!name.equals(".."));
  // The legacy launcher can set ANDROID_DATA=/data/local/tmp. Follow the same
  // directory calculation as UiDevice instead of assuming /data is fixed.
  File directory=new File(Environment.getDataDirectory(),"local/tmp");
  assertTrue("Cannot create dump directory",directory.isDirectory()||directory.mkdirs());
  File output=new File(directory,name);
  assertTrue("Cannot remove old hierarchy",!output.exists()||output.delete());
  getUiDevice().waitForIdle(1500);
  getUiDevice().dumpWindowHierarchy(name);
  assertTrue("No accessibility hierarchy available",output.isFile()&&output.length()>0);
  System.out.println("DUMP_PATH="+output.getAbsolutePath());
 }
}
