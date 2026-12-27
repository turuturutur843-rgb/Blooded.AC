package com.bloodedvr.launcher;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.net.UnknownHostException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Set;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.function.Consumer;

final class Launcher {
    private static final String TAG = "Blooded.ACLauncher";
    private static final String LOADER = "libmain.so";
    private static final String ORIGINAL = "libmain_original.so";
    private static final String IN_APK = "lib/arm64-v8a/libmain.so";
    private static final int LOG_LINES = 60;
    private static final long SPARE_BYTES = 50L << 20;

    private final Context context;
    private final Consumer<String> show;
    private final ExecutorService jobs = Executors.newSingleThreadExecutor();
    private final ExecutorService checks = Executors.newFixedThreadPool(2);
    private final ArrayDeque<String> log = new ArrayDeque<>();
    private final Root root = new Root();
    private final File work;

    private String rootState = "wait";
    private String rootText = "Checking";
    private String gameState = "wait";
    private String gameText = "Checking";
    private String menuState = "wait";
    private String menuText = "Checking";
    private String soundState = "wait";
    private String soundText = "Checking";
    private Map<String, Long> sounds = new HashMap<>();
    private final List<WorkshopProject> inventions = new ArrayList<>();
    private final List<CatalogSound> catalogSounds = new ArrayList<>();
    private final Set<String> importedInventions = new HashSet<>();
    private final Set<String> importedCatalogSounds = new HashSet<>();
    private String workshopCursor = "";
    private boolean workshopHasMore;
    private boolean workshopLoaded;
    private boolean catalogSoundsLoaded;
    private String previewingSoundId = "";
    private boolean loaderInstalled;
    private boolean menuInstalled;
    private boolean newestInstalled;
    private boolean busy;
    private int percent = -1;
    private PackageInfo game;
    private Release release;

    Launcher(Context context, Consumer<String> show) {
        this.context = context;
        this.show = show;
        work = new File(context.getFilesDir(), "work");
        android.content.SharedPreferences saved = context.getSharedPreferences("catalog-imports", Context.MODE_PRIVATE);
        importedInventions.addAll(saved.getStringSet("inventions", Collections.emptySet()));
        importedCatalogSounds.addAll(saved.getStringSet("sounds", Collections.emptySet()));
    }

    void refresh() {
        start(this::check);
    }

    void patch() {
        start(() -> {
            if (!root.ready() || game == null || release == null) check();
            if (!root.ready() || game == null || release == null) throw new IOException("Fix the red parts, then press Patch again");
            File menu = menuFile();
            if (!menu.isFile() || !release.sha256.equals(Files.sha256(menu))) {
                long space = work.getUsableSpace();
                if (space < release.size * 3 + SPARE_BYTES) throw new IOException("There is not enough free space on your headset");
                note("Downloading " + release.name + " from GitHub");
                Files.download(release, menu, total -> progress((int) (total * 100 / Math.max(release.size, 1))));
                progress(-1);
            }
            prepare();
            run("patch.sh");
            note("Patched. Open Animal Company and press Y");
            readInstalled();
        });
    }

    void unpatch() {
        start(() -> {
            if (!root.ready() || game == null) check();
            if (!root.ready() || game == null) throw new IOException("Superuser and Animal Company are both needed to unpatch");
            prepare();
            run("unpatch.sh");
            note("Unpatched. Your menu settings were kept");
            readInstalled();
        });
    }

    void refreshInventions() {
        start(() -> {
            note("Loading recent Mikeybox Workshop inventions");
            WorkshopApi.Page page = WorkshopApi.page("");
            synchronized (this) {
                inventions.clear();
                addProjects(page.projects);
                workshopCursor = page.nextCursor;
                workshopHasMore = !workshopCursor.isEmpty();
                workshopLoaded = true;
                publish();
            }
            note("Loaded " + page.projects.size() + " public Workshop projects");
        });
    }

    void moreInventions() {
        start(() -> {
            String cursor;
            synchronized (this) {
                if (!workshopHasMore || workshopCursor.isEmpty()) return;
                cursor = workshopCursor;
            }
            note("Loading more Workshop inventions");
            WorkshopApi.Page page = WorkshopApi.page(cursor);
            synchronized (this) {
                addProjects(page.projects);
                workshopCursor = page.nextCursor;
                workshopHasMore = !workshopCursor.isEmpty();
                publish();
            }
            note("Loaded " + page.projects.size() + " more Workshop projects");
        });
    }

    void downloadInvention(String id) {
        start(() -> {
            if (!root.ready() || game == null) check();
            if (!root.ready() || game == null) throw new IOException("Superuser and Animal Company are needed to install inventions");
            WorkshopProject project = findProject(id);
            if (project == null) throw new IOException("Refresh the Inventions tab and choose a public project");
            if (importedInventions.contains(project.id)) {
                note(project.title + " is already in your Inventions folder");
                return;
            }
            note("Downloading " + project.title + " from Mikeybox Workshop");
            List<WorkshopApi.DownloadedDocument> documents;
            try { documents = WorkshopApi.download(project); }
            catch (WorkshopApi.IOExceptionLike failure) { throw new IOException(failure.getMessage(), failure); }
            File folder = inventionFolder();
            if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException("Could not make the invention download folder");
            for (WorkshopApi.DownloadedDocument document : documents) {
                byte[] bytes = document.json.getBytes(StandardCharsets.UTF_8);
                if (bytes.length == 0 || bytes.length > WorkshopApi.MAX_BYTES) throw new IOException("An invention document is empty or larger than 5 MB");
                Files.write(new File(folder, document.fileName), new ByteArrayInputStream(bytes));
            }
            run("inventions.sh");
            importedInventions.add(project.id);
            context.getSharedPreferences("catalog-imports", Context.MODE_PRIVATE).edit()
                    .putStringSet("inventions", new HashSet<>(importedInventions)).apply();
            synchronized (this) { publish(); }
            note("Added " + documents.size() + " invention document(s) from " + project.title + " to Blooded.AC/unityitems");
        });
    }

    void refreshCatalogSounds() {
        start(() -> {
            note("Loading BlueStar sound catalog");
            List<CatalogSound> found;
            try { found = CatalogSound.all(); }
            catch (Exception failure) { throw new IOException(failure.getMessage(), failure); }
            synchronized (this) {
                catalogSounds.clear();
                catalogSounds.addAll(found);
                catalogSoundsLoaded = true;
                publish();
            }
            note("Loaded " + found.size() + " sounds");
        });
    }

    void downloadCatalogSound(String id) {
        start(() -> {
            if (!root.ready() || game == null) check();
            if (!root.ready() || game == null) throw new IOException("Superuser and Animal Company are needed to install sounds");
            CatalogSound sound = findCatalogSound(id);
            if (sound == null) throw new IOException("Refresh the Sounds tab and choose a catalog sound");
            if (importedCatalogSounds.contains(sound.id)) {
                note(sound.name + " is already in your Sound Board folder");
                return;
            }
            note("Downloading " + sound.name + " from BlueStar");
            sound.download(soundFolder(), total -> progress((int) Math.min(99, total * 100 / Math.max(sound.size, 1))));
            progress(-1);
            run("sounds.sh");
            Files.clear(soundFolder());
            importedCatalogSounds.add(sound.id);
            context.getSharedPreferences("catalog-imports", Context.MODE_PRIVATE).edit()
                    .putStringSet("sounds", new HashSet<>(importedCatalogSounds)).apply();
            readInstalled();
            synchronized (this) { publish(); }
            note("Added " + sound.name + " to Sound Board. It appears automatically when you open Sound Board");
        });
    }

    void previewCatalogSound(String id, Consumer<File> ready) {
        start(() -> {
            CatalogSound sound = findCatalogSound(id);
            if (sound == null) throw new IOException("Refresh the Sounds tab and choose a catalog sound");
            synchronized (this) {
                previewingSoundId = id;
                publish();
            }
            File folder = new File(context.getCacheDir(), "bluestar-preview");
            Files.clear(folder);
            try {
                note("Downloading temporary preview of " + sound.name);
                File downloaded = sound.downloadPreview(folder, total -> progress((int) Math.min(99, total * 100 / Math.max(sound.size, 1))));
                progress(-1);
                note("Playing preview: " + sound.name);
                ready.accept(downloaded);
            } catch (Exception failure) {
                synchronized (this) {
                    if (previewingSoundId.equals(id)) previewingSoundId = "";
                    publish();
                }
                Files.clear(folder);
                throw failure;
            }
        });
    }

    synchronized void previewFinished(String id) {
        if (id == null || id.isEmpty() || !previewingSoundId.equals(id)) return;
        previewingSoundId = "";
        publish();
    }

    synchronized void stopPreviewState() {
        previewingSoundId = "";
        publish();
    }

    private synchronized void addProjects(List<WorkshopProject> found) {
        for (WorkshopProject project : found) {
            boolean duplicate = false;
            for (WorkshopProject entry : inventions) if (entry.id.equals(project.id)) { duplicate = true; break; }
            if (!duplicate) inventions.add(project);
        }
    }

    private synchronized WorkshopProject findProject(String id) {
        for (WorkshopProject project : inventions) if (project.id.equals(id)) return project;
        return null;
    }

    private synchronized CatalogSound findCatalogSound(String id) {
        for (CatalogSound sound : catalogSounds) if (sound.id.equals(id)) return sound;
        return null;
    }

    private File inventionFolder() {
        return new File(work, "inventions");
    }

    void importSounds() {
        start(() -> {
            if (!root.ready() || game == null) check();
            if (!root.ready() || game == null) throw new IOException("Superuser and Animal Company are both needed to import sounds");
            note("Looking for emote sounds on GitHub");
            List<Sound> found = Sound.all(Files.read(Sound.LIST));
            if (found.isEmpty()) throw new IOException("There are no emote sounds on GitHub");
            readInstalled();
            List<Sound> missing = new ArrayList<>();
            long size = 0;
            for (Sound sound : found) {
                Long installed = sounds.get(sound.name);
                if (installed != null && installed == sound.size) continue;
                missing.add(sound);
                size += sound.size;
            }
            if (missing.isEmpty()) {
                note("You already have all " + found.size() + " emote sounds");
                return;
            }
            fetch(missing, size);
            run("sounds.sh");
            Files.clear(soundFolder());
            note("Added " + missing.size() + " emote sounds. The Sound Board refreshes its file list automatically");
            readInstalled();
        });
    }

    private void fetch(List<Sound> missing, long size) throws IOException {
        File folder = soundFolder();
        if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException("Could not make the work folder");
        if (folder.getUsableSpace() < size * 2 + SPARE_BYTES) throw new IOException("There is not enough free space on your headset");
        note("Downloading " + missing.size() + " sounds, " + Math.max(size >> 20, 1) + " MB");
        long before = 0;
        for (Sound sound : missing) {
            File file = new File(folder, sound.name);
            long start = before;
            if (file.length() != sound.size) Files.download(sound, file, total -> progress((int) ((start + total) * 100 / size)));
            before += sound.size;
        }
        progress(-1);
    }

    private File soundFolder() {
        return new File(work, "sounds");
    }

    synchronized void note(String text) {
        if (log.size() >= LOG_LINES) log.removeFirst();
        log.addLast(text);
        Log.i(TAG, text);
        publish();
    }

    private interface Job {
        void run() throws Exception;
    }

    private synchronized void start(Job job) {
        if (busy) return;
        busy = true;
        publish();
        jobs.execute(() -> {
            try {
                job.run();
            } catch (UnknownHostException offline) {
                note("No internet. Connect your headset and try again");
            } catch (Exception problem) {
                note(problem.getMessage() == null ? problem.toString() : problem.getMessage());
            } finally {
                synchronized (this) {
                    busy = false;
                    percent = -1;
                    publish();
                }
            }
        });
    }

    private void check() throws Exception {
        synchronized (this) {
            rootState = gameState = menuState = soundState = "wait";
            rootText = gameText = menuText = soundText = "Checking";
            publish();
        }
        findGame();
        Future<?> rootCheck = checks.submit(this::findRoot);
        Future<?> menuCheck = checks.submit(this::findMenu);
        rootCheck.get();
        menuCheck.get();
        readInstalled();
    }

    private void findRoot() {
        boolean found = root.check();
        synchronized (this) {
            rootState = found ? "ok" : "bad";
            rootText = found ? "Ready" : "Not allowed yet. Allow Blooded.AC in your root app, then press Refresh";
            publish();
        }
    }

    private synchronized void findGame() {
        try {
            game = context.getPackageManager().getPackageInfo(Script.GAME, 0);
            gameState = "ok";
            gameText = "Version " + game.versionName;
        } catch (PackageManager.NameNotFoundException missing) {
            game = null;
            gameState = "bad";
            gameText = "Not installed";
        }
        publish();
    }

    private void findMenu() {
        Release found = null;
        String text = "No published release containing " + Release.FILE + " in " + Release.REPO;
        try {
            found = Release.newest(Files.read(Release.LIST));
            if (found != null) text = found.name + ", " + (found.size >> 20) + " MB";
        } catch (UnknownHostException offline) {
            text = "No internet. Connect your headset, then press Refresh";
        } catch (IOException | JSONException problem) {
            text = problem.getMessage();
        }
        synchronized (this) {
            release = found;
            menuState = found == null ? "bad" : "ok";
            menuText = text;
            publish();
        }
    }

    private void readInstalled() throws Exception {
        if (!root.ready() || game == null) {
            synchronized (this) {
                soundState = "none";
                soundText = "Superuser and Animal Company are needed first";
                publish();
            }
            return;
        }
        prepare();
        boolean loader = false;
        String menu = "";
        Map<String, Long> heard = new HashMap<>();
        for (String line : root.run(script("status.sh"), line -> {})) {
            if (line.equals("loader: yes")) loader = true;
            if (line.startsWith("menu: ")) menu = line.substring(6);
            String[] sound = line.split(" ", 3);
            if (sound.length == 3 && sound[0].equals("sound:") && sound[1].matches("\\d{1,12}") && Sound.named(sound[2])) heard.put(sound[2], Long.parseLong(sound[1]));
        }
        synchronized (this) {
            loaderInstalled = loader;
            menuInstalled = !menu.isEmpty();
            newestInstalled = release != null && release.sha256.equals(menu);
            sounds = heard;
            soundState = heard.isEmpty() ? "none" : "ok";
            soundText = heard.isEmpty() ? "None yet. Import gets them from GitHub" : heard.size() + " in your Sounds folder";
            publish();
        }
    }

    private void prepare() throws IOException {
        if (!work.isDirectory() && !work.mkdirs()) throw new IOException("Could not make the work folder");
        try (InputStream input = context.getAssets().open(LOADER)) {
            Files.write(new File(work, LOADER), input);
        }
        ApplicationInfo info = game.applicationInfo;
        List<String> apks = new ArrayList<>();
        apks.add(info.sourceDir);
        if (info.splitSourceDirs != null) Collections.addAll(apks, info.splitSourceDirs);
        for (String apk : apks) {
            if (Files.extract(new File(apk), IN_APK, new File(work, ORIGINAL))) return;
        }
        throw new IOException("This Animal Company version has no " + LOADER);
    }

    private String script(String name) throws IOException {
        String text = Script.build(asset("common.sh"), asset(name), game.applicationInfo.nativeLibraryDir, work.getPath(), game.applicationInfo.uid);
        File file = new File(work, "run.sh");
        Files.write(file, new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8)));
        return file.getPath();
    }

    private void run(String name) throws IOException {
        String error = Script.error(root.run(script(name), line -> {
            if (line.startsWith("step: ")) note(line.substring(6));
        }));
        if (error != null) throw new IOException(error);
    }

    private String asset(String name) throws IOException {
        try (InputStream input = context.getAssets().open(name)) {
            return Files.text(input);
        }
    }

    private File menuFile() throws IOException {
        if (!work.isDirectory() && !work.mkdirs()) throw new IOException("Could not make the work folder");
        return new File(work, Release.FILE);
    }

    private synchronized void progress(int value) {
        if (percent == value) return;
        percent = value;
        publish();
    }

    private synchronized void publish() {
        try {
            JSONObject state = new JSONObject();
            state.put("root", part(rootState, rootText));
            state.put("game", part(gameState, gameText));
            state.put("menu", part(menuState, menuText));
            state.put("sounds", part(soundState, soundText));
            JSONArray inventionItems = new JSONArray();
            for (WorkshopProject project : inventions) inventionItems.put(project.state(importedInventions.contains(project.id)));
            JSONArray soundItems = new JSONArray();
            for (CatalogSound sound : catalogSounds) {
                soundItems.put(new JSONObject().put("id", sound.id).put("name", sound.name)
                        .put("size", sound.size).put("imported", importedCatalogSounds.contains(sound.id)));
            }
            state.put("inventions", inventionItems);
            state.put("inventionsLoaded", workshopLoaded);
            state.put("inventionsHasMore", workshopHasMore);
            state.put("catalogSounds", soundItems);
            state.put("catalogSoundsLoaded", catalogSoundsLoaded);
            state.put("previewingSoundId", previewingSoundId);
            state.put("patched", loaderInstalled && menuInstalled);
            state.put("newest", newestInstalled);
            state.put("busy", busy);
            state.put("percent", percent);
            state.put("log", new JSONArray(log));
            show.accept(state.toString());
        } catch (JSONException impossible) {
            throw new IllegalStateException(impossible);
        }
    }

    private static JSONObject part(String state, String text) throws JSONException {
        return new JSONObject().put("state", state).put("text", text);
    }
}
