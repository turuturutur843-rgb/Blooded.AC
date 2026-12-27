package com.bloodedvr.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

final class WorkshopProject {
    final String id;
    final String title;
    final String description;
    final String kind;
    final String visibility;
    final long contentBytes;
    final int revision;
    final String owner;
    final String tags;
    final String thumbnailUrl;

    private WorkshopProject(String id, String title, String description, String kind, String visibility,
                            long contentBytes, int revision, String owner, String tags, String thumbnailUrl) {
        this.id = id;
        this.title = title;
        this.description = description;
        this.kind = kind;
        this.visibility = visibility;
        this.contentBytes = contentBytes;
        this.revision = revision;
        this.owner = owner;
        this.tags = tags;
        this.thumbnailUrl = thumbnailUrl;
    }

    static WorkshopProject read(JSONObject value) throws JSONException {
        String id = value.optString("id", "");
        String title = value.optString("title", "Untitled invention");
        String kind = value.optString("kind", "");
        String visibility = value.optString("visibility", "public");
        if (!id.matches("[0-9a-fA-F-]{36}") || !"public".equalsIgnoreCase(visibility)) return null;
        if (!kind.equals("workspace") && !kind.equals("goop") && !kind.equals("invention")) return null;
        JSONObject ownerValue = value.optJSONObject("owner");
        String owner = ownerValue == null ? "" : ownerValue.optString("displayName", "");
        JSONArray tagValues = value.optJSONArray("tags");
        StringBuilder tags = new StringBuilder();
        if (tagValues != null) {
            for (int i = 0; i < tagValues.length(); ++i) {
                if (tags.length() > 0) tags.append(" · ");
                tags.append(tagValues.optString(i, ""));
            }
        }
        String thumbnailUrl = value.optString("thumbnailUrl", "");
        if (!thumbnailUrl.startsWith("https://workshop.mikeybox.ai/"))
            thumbnailUrl = "https://workshop.mikeybox.ai/api/projects/" + id + "/thumbnail";
        return new WorkshopProject(id, title, value.optString("description", ""), kind, visibility,
                value.optLong("contentBytes", 0), value.optInt("revision", 1), owner, tags.toString(), thumbnailUrl);
    }

    String fileName() {
        String safe = title.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_").replaceAll("\\s+", " ").trim();
        safe = safe.replaceAll("[. ]+$", "");
        if (safe.length() > 64) safe = safe.substring(0, 64).trim();
        if (safe.isEmpty()) safe = "Invention";
        return safe + "-" + id.substring(0, 8) + ".json";
    }

    JSONObject state(boolean downloaded) throws JSONException {
        return new JSONObject().put("id", id).put("title", title).put("description", description)
                .put("kind", kind).put("owner", owner).put("tags", tags)
                .put("contentBytes", contentBytes).put("thumbnailUrl", thumbnailUrl)
                .put("downloaded", downloaded);
    }
}
