/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.res.AssetManager;
import android.util.Xml;
import org.xmlpull.v1.XmlPullParser;
import java.io.*;
import java.util.*;

/** Discover installed data APKs without loading any code from their packages. */
final class FaceplatePacs {
    static final String ACTION = "org.nonpareil.plus.FACEPLATE_PAC";
    private static final String PREFIX = "org.nonpareil.plus.faceplates.";
    private final Map<String,File> faces = new TreeMap<>();

    private final Map<String,String> titles = new HashMap<>();
    /** A pac face's optional variants, by the face's key: each another KML beside the base one, sharing its
     *  faces and fonts (Win32's np_known_pac_variants). The labels are skin labels, pac-ID-VARIANT. */
    private final Map<String,List<String>> variants = new HashMap<>();
    String title(String model,String skin) { return titles.get(model + "-" + skin); }

    /** The pac face a skin label belongs to (itself, or the base of a variant), or null for a skin not from a pac. */
    String base(String model, String skin) {
        String key = model + "-" + skin;
        if (variants.containsKey(key) || faces.containsKey(key) && !skin.matches("pac-[a-z0-9]+-[a-z0-9]+")) return skin;
        for (Map.Entry<String,List<String>> entry : variants.entrySet())
            if (entry.getKey().startsWith(model + "-") && entry.getValue().contains(skin))
                return entry.getKey().substring(model.length() + 1);
        return null;
    }

    /** The variants of the pac face a skin belongs to: empty when it has none. */
    List<String> variants(String model, String skin) {
        String base = base(model, skin);
        List<String> found = base == null ? null : variants.get(model + "-" + base);
        return found == null ? Collections.emptyList() : found;
    }

    boolean isVariant(String model, String skin) {
        String base = base(model, skin);
        return base != null && !base.equals(skin);
    }

    void addLabels(String model, Set<String> labels) {
        for (String name : faces.keySet())
            if (name.startsWith(model + "-")) labels.add(name.substring(model.length() + 1));
    }

    File get(String model, String skin) { return faces.get(model + "-" + skin); }

    static Set<String> packages(Context context) {
        PackageManager pm = context.getPackageManager();
        Set<String> packages = new TreeSet<>();
        for (ResolveInfo match : pm.queryIntentActivities(new Intent(ACTION), 0))
            packages.add(match.activityInfo.packageName);
        packages.removeIf(pkg -> !pkg.startsWith(PREFIX) || !pkg.substring(PREFIX.length()).matches("[a-z0-9]{1,24}"));
        return packages;
    }

    static FaceplatePacs discover(Context context, Set<String> packages) {
        FaceplatePacs result = new FaceplatePacs();
        PackageManager pm = context.getPackageManager();
        File cache = new File(context.getCacheDir(), "faceplate-pacs");
        Set<String> live = new HashSet<>();
        for (String pkg : packages) {
            String id = pkg.substring(PREFIX.length());
            try {
                String key = id + "-" + pm.getPackageInfo(pkg, 0).lastUpdateTime;
                live.add(key);
                AssetManager assets = pm.getResourcesForApplication(pkg).getAssets();
                FaceplatePacs pack = new FaceplatePacs();
                pack.read(context, assets, id, new File(cache, key));
                result.faces.putAll(pack.faces);
                result.titles.putAll(pack.titles);
                result.variants.putAll(pack.variants);
            } catch (Exception ex) {
                android.util.Log.w("FaceplatePacs", "Skipping " + pkg, ex);
            }
        }
        File[] previous = cache.listFiles();
        if (previous != null) for (File f : previous)
            if (!live.contains(f.getName())) {
                File[] folders = f.listFiles();
                if (folders != null) for (File folder : folders) CalculatorBundle.deleteDirectory(folder);
                f.delete();
            }
        return result;
    }

    private void read(Context app, AssetManager assets, String id, File directory) throws Exception {
        String root = "faceplate-pacs/" + id + "/";
        try (InputStream stream = assets.open(root + "manifest.xml")) {
            XmlPullParser xml = Xml.newPullParser();
            xml.setInput(stream, "UTF-8");
            if (xml.nextTag() != XmlPullParser.START_TAG || !"faceplate-pac".equals(xml.getName()) ||
                !"1".equals(xml.getAttributeValue(null, "version")) || !id.equals(xml.getAttributeValue(null, "id"))) return;
            String title = xml.getAttributeValue(null,"title");
            while (xml.nextTag() == XmlPullParser.START_TAG) {
                if (!"face".equals(xml.getName())) throw new IOException("Unexpected manifest entry");
                String model = xml.getAttributeValue(null, "model");
                // Optional <variant id="..."/> entries name another KML beside the base one, MODEL-ID.kml.
                List<String> named = new ArrayList<>();
                while (xml.nextTag() == XmlPullParser.START_TAG) {
                    if (!"variant".equals(xml.getName())) throw new IOException("Unexpected nested face entry");
                    String variant = xml.getAttributeValue(null, "id");
                    if (variant != null && variant.matches("[a-z0-9]{1,24}") && !named.contains(variant)) named.add(variant);
                    if (xml.nextTag() != XmlPullParser.END_TAG) throw new IOException("Unexpected nested variant entry");
                }
                xml.require(XmlPullParser.END_TAG, null, "face");
                if (model != null && model.matches("[a-z0-9]{1,24}") &&
                    new File(app.getFilesDir(), "calculators/" + model + "/" + model + ".ncd").isFile()) {
                    String key = model + "-pac-" + id;
                    String folder = model + "-" + id;
                    File kml = new File(directory, folder + "/" + model + ".kml");
                    List<String> listed = Arrays.asList(assets.list(root + folder));
                    named.removeIf(variant -> !listed.contains(model + "-" + variant + ".kml"));
                    if (!kml.isFile()) extract(assets, root + folder, kml, named);
                    faces.put(key, kml);
                    if (title != null && !title.isEmpty()) titles.put(key,title);
                    List<String> labels = new ArrayList<>();
                    for (String variant : named) {
                        String label = "pac-" + id + "-" + variant;
                        File other = new File(kml.getParentFile(), model + "-" + variant + ".kml");
                        if (!other.isFile()) continue;
                        faces.put(model + "-" + label, other);
                        if (title != null && !title.isEmpty()) titles.put(model + "-" + label, title);
                        labels.add(label);
                    }
                    if (!labels.isEmpty()) variants.put(key, labels);
                }
            }
        }
    }

    private static void extract(AssetManager assets, String path, File kml, List<String> named) throws IOException {
        String model = kml.getName().substring(0, kml.getName().length() - 4);
        Set<String> kmls = new HashSet<>();
        kmls.add(kml.getName());
        for (String variant : named) kmls.add(model + "-" + variant + ".kml");
        File dir = kml.getParentFile();
        File stage = new File(dir.getParentFile(), dir.getName() + ".tmp");
        CalculatorBundle.deleteDirectory(stage);
        if (!stage.mkdirs()) throw new IOException("Cannot create " + stage);
        try {
            int count = 0;
            long bytes = 0;
            for (String name : assets.list(path)) {
                if (!name.matches("[A-Za-z0-9_-][A-Za-z0-9_.-]{0,127}") ||
                    !(kmls.contains(name) || name.matches("(?i).+\\.(png|face|ttf)")))
                    throw new IOException("Unexpected faceplate file " + name);
                if (++count > 200) throw new IOException("Too many faceplate files");
                try (InputStream in = assets.open(path + "/" + name);
                     OutputStream out = new FileOutputStream(new File(stage, name))) {
                    byte[] buffer = new byte[8192];
                    int n;
                    while ((n = in.read(buffer)) != -1) {
                        bytes += n;
                        if (bytes > 64L*1024*1024) throw new IOException("Faceplate too large");
                        out.write(buffer, 0, n);
                    }
                }
            }
            // The base KML and each variant's: the same image policy, and each must open this model.
            for (String name : kmls) {
                File staged = new File(stage, name);
                if (!staged.isFile()) continue;
                CalculatorBundle.kmlImagePolicy(staged, stage);
                StringBuilder found = new StringBuilder(), error = new StringBuilder();
                if (!MainActivity.skinPreflight(staged.getPath(), found, error) || !model.contentEquals(found))
                    throw new IOException("Invalid faceplate: " + error);
            }
            if (!stage.renameTo(dir)) throw new IOException("Cannot install " + dir);
        } finally {
            CalculatorBundle.deleteDirectory(stage);
        }
    }
}
