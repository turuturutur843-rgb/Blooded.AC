package com.bloodedvr.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.function.LongConsumer;

final class CatalogSound {
    static final String BASE = "https://bluestar112.org";
    static final String LIST = BASE + "/api/list?type=sound";
    static final long MAX_BYTES = 50L << 20;

    final String id;
    final String name;
    final long size;
    final long added;
    final boolean bot;

    private CatalogSound(String id, String name, long size, long added, boolean bot) {
        this.id = id;
        this.name = name;
        this.size = size;
        this.added = added;
        this.bot = bot;
    }

    static List<CatalogSound> all() throws IOException, JSONException {
        String response = Files.readApi(LIST, BASE + "/");
        Object parsed = new JSONArray(response);
        JSONArray entries = (JSONArray) parsed;
        List<CatalogSound> sounds = new ArrayList<>();
        for (int i = 0; i < entries.length(); ++i) {
            JSONObject item = entries.optJSONObject(i);
            if (item == null) continue;
            String id = item.optString("id", "");
            String name = item.optString("name", "");
            long size = item.optLong("size", 0);
            if (!id.matches("[A-Za-z0-9._-]{1,180}") || name.isEmpty() || size <= 0 || size > MAX_BYTES) continue;
            sounds.add(new CatalogSound(id, name, size, item.optLong("added", 0), item.optInt("bot", 0) != 0));
        }
        return sounds;
    }

    String targetName(String extension) {
        String safe = name.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_").replaceAll("\\s+", " ").trim();
        safe = safe.replaceAll("\\.(mp3|ogg|wav|m4a)$", "").replaceAll("[. ]+$", "");
        if (safe.length() > 64) safe = safe.substring(0, 64).trim();
        if (safe.isEmpty()) safe = "Sound";
        String suffix = id.length() > 6 ? id.substring(id.length() - 6) : id;
        return safe + "-" + suffix + extension;
    }

    File download(File folder, LongConsumer progress) throws IOException {
        if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException("Could not make the sound download folder");
        String encoded;
        try { encoded = URLEncoder.encode(id, "UTF-8"); }
        catch (Exception impossible) { throw new IOException("Could not encode sound ID", impossible); }
        String[] urls = {
            BASE + "/s/" + encoded + ".mp3?dl=1",
            BASE + "/api/download?type=sound&id=" + encoded,
            BASE + "/api/download?id=" + encoded,
            BASE + "/api/sound?id=" + encoded,
            BASE + "/api/file?id=" + encoded,
            BASE + "/api/get?id=" + encoded,
            BASE + "/api/audio?id=" + encoded,
            BASE + "/api/download/" + encoded,
            BASE + "/api/download/sound/" + encoded,
            BASE + "/api/sounds/" + encoded,
            BASE + "/api/sounds/" + encoded + "/download",
            BASE + "/download/" + encoded,
            BASE + "/sounds/" + encoded
        };
        String problem = "No supported sound download route was found";
        for (String address : urls) {
            HttpURLConnection connection = null;
            File part = new File(folder, id + ".part");
            try {
                connection = (HttpURLConnection) new java.net.URL(address).openConnection();
                connection.setConnectTimeout(20000);
                connection.setReadTimeout(60000);
                connection.setRequestProperty("User-Agent", "Blooded.AC-Launcher");
                connection.setRequestProperty("Accept", "*/*");
                connection.setRequestProperty("Referer", BASE + "/");
                int code = connection.getResponseCode();
                if (code == 404 || code == 405 || code == 410) continue;
                if (code != 200) {
                    problem = "Sound server answered with HTTP " + code;
                    continue;
                }
                String type = connection.getContentType();
                long declared = connection.getContentLengthLong();
                if (declared > MAX_BYTES) throw new IOException("Sound is larger than 50 MB");
                byte[] prefix = new byte[16];
                int prefixCount = 0;
                long total = 0;
                try (InputStream input = new BufferedInputStream(connection.getInputStream());
                     FileOutputStream output = new FileOutputStream(part)) {
                    byte[] buffer = new byte[65536];
                    for (int count; (count = input.read(buffer)) != -1;) {
                        total += count;
                        if (total > MAX_BYTES) throw new IOException("Sound is larger than 50 MB");
                        int take = Math.min(count, prefix.length - prefixCount);
                        if (take > 0) {
                            System.arraycopy(buffer, 0, prefix, prefixCount, take);
                            prefixCount += take;
                        }
                        output.write(buffer, 0, count);
                        progress.accept(total);
                    }
                }
                if (total == 0) throw new IOException("Sound download was empty");
                if (size > 0 && total != size) throw new IOException("Sound size did not match the catalog listing");
                String extension = extension(type, prefix, prefixCount);
                if (extension == null) throw new IOException("The server response was not a supported audio file");
                File target = new File(folder, targetName(extension));
                if (target.exists() && !target.delete()) throw new IOException("Could not replace the downloaded sound");
                if (!part.renameTo(target)) throw new IOException("Could not save the sound file");
                return target;
            } catch (IOException failure) {
                problem = failure.getMessage() == null ? failure.toString() : failure.getMessage();
                part.delete();
            } finally {
                if (connection != null) connection.disconnect();
            }
        }
        throw new IOException(problem + ". The supplied sound listing only includes IDs, names and sizes.");
    }

    private static String extension(String type, byte[] bytes, int length) {
        String mime = type == null ? "" : type.toLowerCase(Locale.ROOT);
        if (mime.contains("mpeg") || mime.contains("mp3")) return ".mp3";
        if (mime.contains("wav") || mime.contains("wave")) return ".wav";
        if (mime.contains("ogg") || mime.contains("vorbis")) return ".ogg";
        if (mime.contains("mp4") || mime.contains("m4a")) return ".m4a";
        if (length >= 12 && bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F'
                && bytes[8] == 'W' && bytes[9] == 'A' && bytes[10] == 'V' && bytes[11] == 'E') return ".wav";
        if (length >= 4 && bytes[0] == 'O' && bytes[1] == 'g' && bytes[2] == 'g' && bytes[3] == 'S') return ".ogg";
        if (length >= 8 && bytes[4] == 'f' && bytes[5] == 't' && bytes[6] == 'y' && bytes[7] == 'p') return ".m4a";
        if (length >= 3 && bytes[0] == 'I' && bytes[1] == 'D' && bytes[2] == '3') return ".mp3";
        if (length >= 2 && (bytes[0] & 0xff) == 0xff && (bytes[1] & 0xe0) == 0xe0) return ".mp3";
        return null;
    }
}
