package com.bloodedvr.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

final class BlueStarInvention {
    static final String BASE = "https://bluestar112.org";
    static final String LIST = BASE + "/api/list?type=item";
    static final int MAX_BYTES = 5 * 1024 * 1024;

    final String id;
    final String name;
    final long size;
    final long added;
    final int parts;
    final boolean bot;

    private BlueStarInvention(String id, String name, long size, long added, int parts, boolean bot) {
        this.id = id;
        this.name = name;
        this.size = size;
        this.added = added;
        this.parts = parts;
        this.bot = bot;
    }

    static List<BlueStarInvention> all() throws IOException, JSONException {
        String response = Files.readApi(LIST, BASE + "/");
        JSONArray entries = new JSONArray(response);
        List<BlueStarInvention> inventions = new ArrayList<>();
        for (int i = 0; i < entries.length(); ++i) {
            JSONObject item = entries.optJSONObject(i);
            if (item == null) continue;
            String id = item.optString("id", "");
            String name = item.optString("name", "");
            long size = item.optLong("size", 0);
            if (!id.matches("[A-Za-z0-9._-]{1,180}") || name.isEmpty() || size <= 0 || size > MAX_BYTES) continue;
            inventions.add(new BlueStarInvention(id, name, size, item.optLong("added", 0),
                    item.optInt("parts", 0), item.optInt("bot", 0) != 0));
        }
        return inventions;
    }

    static String download(BlueStarInvention invention) throws IOException {
        String encoded;
        try { encoded = URLEncoder.encode(invention.id, "UTF-8"); }
        catch (Exception impossible) { throw new IOException("Could not encode invention ID", impossible); }
        String address = BASE + "/i/" + encoded + ".json?dl=1";
        HttpURLConnection connection = null;
        try {
            connection = (HttpURLConnection) new java.net.URL(address).openConnection();
            connection.setConnectTimeout(20000);
            connection.setReadTimeout(60000);
            connection.setRequestProperty("User-Agent", "Blooded.AC-Launcher");
            connection.setRequestProperty("Accept", "application/json, text/plain, */*");
            connection.setRequestProperty("Referer", BASE + "/");
            int code = connection.getResponseCode();
            if (code != 200) throw new IOException("BlueStar answered with HTTP " + code);
            long declared = connection.getContentLengthLong();
            if (declared > MAX_BYTES) throw new IOException("Invention is larger than 5 MB");
            try (InputStream input = new BufferedInputStream(connection.getInputStream());
                 ByteArrayOutputStream output = new ByteArrayOutputStream()) {
                byte[] buffer = new byte[32768];
                for (int count; (count = input.read(buffer)) != -1;) {
                    if (output.size() + count > MAX_BYTES) throw new IOException("Invention is larger than 5 MB");
                    output.write(buffer, 0, count);
                }
                String json = output.toString(StandardCharsets.UTF_8.name()).trim();
                if (json.isEmpty()) throw new IOException("BlueStar returned an empty invention");
                try {
                    if (json.startsWith("[")) new JSONArray(json);
                    else new JSONObject(json);
                } catch (JSONException invalid) {
                    throw new IOException("BlueStar returned invalid invention JSON", invalid);
                }
                return json;
            }
        } finally {
            if (connection != null) connection.disconnect();
        }
    }

    String fileName() {
        String safe = name.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_").replaceAll("\\s+", " ").trim();
        safe = safe.replaceAll("[. ]+$", "");
        if (safe.length() > 64) safe = safe.substring(0, 64).trim();
        if (safe.isEmpty()) safe = "Invention";
        String suffix = id.length() > 8 ? id.substring(id.length() - 8) : id;
        return safe + "-" + suffix + ".json";
    }

    JSONObject state(boolean downloaded) throws JSONException {
        return new JSONObject().put("id", id).put("name", name).put("title", name)
                .put("size", size).put("parts", parts).put("bot", bot)
                .put("downloaded", downloaded);
    }
}
