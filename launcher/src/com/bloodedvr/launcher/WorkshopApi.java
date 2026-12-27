package com.bloodedvr.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.UnsupportedEncodingException;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

final class WorkshopApi {
    static final String BASE = "https://workshop.mikeybox.ai";
    static final String LIST = BASE + "/api/projects";
    static final int MAX_BYTES = 5 * 1024 * 1024;

    static final class Page {
        final List<WorkshopProject> projects;
        final String nextCursor;
        Page(List<WorkshopProject> projects, String nextCursor) {
            this.projects = projects;
            this.nextCursor = nextCursor;
        }
    }

    private WorkshopApi() {
    }

    static Page page(String cursor) throws IOExceptionLike {
        String address = LIST + "?sort=recent&limit=20";
        if (cursor != null && !cursor.isEmpty()) address += "&cursor=" + encode(cursor);
        try {
            JSONObject response = new JSONObject(Files.readApi(address, BASE + "/"));
            JSONObject data = response.optJSONObject("data");
            if (data == null) data = response;
            JSONArray entries = data.optJSONArray("items");
            if (entries == null) throw new IOExceptionLike("Workshop returned an unexpected project list");
            List<WorkshopProject> projects = new ArrayList<>();
            for (int i = 0; i < entries.length(); ++i) {
                JSONObject item = entries.optJSONObject(i);
                if (item == null) continue;
                WorkshopProject project = WorkshopProject.read(item);
                if (project != null && (project.contentBytes <= 0 || project.contentBytes <= MAX_BYTES)) projects.add(project);
            }
            return new Page(projects, data.optString("nextCursor", ""));
        } catch (JSONException error) {
            throw new IOExceptionLike("Workshop returned invalid project JSON", error);
        } catch (java.io.IOException error) {
            throw new IOExceptionLike(error.getMessage(), error);
        }
    }

    static String download(WorkshopProject project) throws IOExceptionLike {
        if (project == null || !project.id.matches("[0-9a-fA-F-]{36}")) throw new IOExceptionLike("Invalid Workshop project");
        String id = project.id;
        String revision = Integer.toString(Math.max(project.revision, 1));
        String[] paths = {
            "/api/projects/" + id + "/download?revision=" + revision,
            "/api/projects/" + id + "/download",
            "/api/projects/" + id + "/export?format=json&revision=" + revision,
            "/api/projects/" + id + "/revisions/" + revision,
            "/api/projects/" + id + "/content?revision=" + revision,
            "/api/projects/" + id + "/documents",
            "/api/projects/" + id + "/document",
            "/api/projects/" + id + "/file",
            "/api/projects/" + id + "/json",
            "/api/projects/" + id + "?download=1",
            "/api/projects/" + id + "?revision=" + revision,
            "/api/projects/" + id
        };
        String lastProblem = "Workshop did not provide an invention JSON download";
        for (String path : paths) {
            try {
                String body = Files.readApiIfFound(BASE + path, BASE + "/");
                if (body == null || body.isEmpty()) continue;
                JSONObject response;
                if (body.trim().startsWith("[")) {
                    response = new JSONObject().put("documents", new JSONArray(body));
                } else {
                    response = new JSONObject(body);
                }
                JSONObject payload = extract(response);
                if (payload == null) {
                    lastProblem = "Workshop endpoint did not return an invention document: " + path;
                    continue;
                }
                payload = normalizeDocuments(payload);
                byte[] bytes = payload.toString().getBytes(StandardCharsets.UTF_8);
                if (bytes.length == 0 || bytes.length > MAX_BYTES) throw new IOExceptionLike("This invention is empty or larger than 5 MB");
                return payload.toString();
            } catch (org.json.JSONException invalid) {
                lastProblem = "Workshop returned non-JSON data from " + path;
            } catch (java.io.IOException problem) {
                lastProblem = problem.getMessage() == null ? problem.toString() : problem.getMessage();
            }
        }
        throw new IOExceptionLike(lastProblem + ". The project listing API did not include a file URL.");
    }

    private static JSONObject extract(JSONObject value) {
        if (isInvention(value)) return value;
        String[] keys = {"data", "project", "workspace", "build", "document", "activeDocument", "json", "jsonData", "activeJson", "content", "file", "export"};
        for (String key : keys) {
            Object child = value.opt(key);
            if (child instanceof JSONObject) {
                JSONObject found = extract((JSONObject) child);
                if (found != null) return found;
            } else if (child instanceof String) {
                try {
                    Object parsed = new JSONObject((String) child);
                    if (parsed instanceof JSONObject) {
                        JSONObject found = extract((JSONObject) parsed);
                        if (found != null) return found;
                    }
                } catch (JSONException ignored) {
                }
            }
        }
        JSONObject root = value.optJSONObject("root");
        if (root != null && root.has("itemID")) {
            try { return new JSONObject().put("rootItem", root).put("version", value.optInt("version", 1)); }
            catch (JSONException ignored) { return null; }
        }
        return null;
    }

    private static JSONObject normalizeDocuments(JSONObject value) {
        JSONArray documents = value.optJSONArray("documents");
        if (documents == null) return value;
        for (int i = 0; i < documents.length(); ++i) {
            JSONObject document = documents.optJSONObject(i);
            if (document == null || document.optJSONObject("root") != null) continue;
            JSONObject root = document.optJSONObject("rootItem");
            if (root == null) root = document.optJSONObject("item");
            if (root == null && document.optString("itemID", "").length() > 0) {
                root = new JSONObject();
                java.util.Iterator<String> keys = document.keys();
                while (keys.hasNext()) {
                    String key = keys.next();
                    try { root.put(key, document.opt(key)); }
                    catch (JSONException ignored) { }
                }
            }
            if (root != null && root.optString("itemID", "").length() > 0) {
                try { document.put("root", root); }
                catch (JSONException ignored) { }
            }
        }
        return value;
    }

    private static boolean isInvention(JSONObject value) {
        if (value.optString("itemID", "").length() > 0) return true;
        JSONObject root = value.optJSONObject("rootItem");
        if (root != null && root.optString("itemID", "").length() > 0) return true;
        JSONObject item = value.optJSONObject("item");
        if (item != null && item.optString("itemID", "").length() > 0) return true;
        JSONArray documents = value.optJSONArray("documents");
        if (documents != null) {
            for (int i = 0; i < documents.length(); ++i) {
                JSONObject document = documents.optJSONObject(i);
                if (document == null) continue;
                JSONObject documentRoot = document.optJSONObject("root");
                if (documentRoot != null && documentRoot.optString("itemID", "").length() > 0) return true;
                JSONObject documentItem = document.optJSONObject("item");
                if (documentItem != null && documentItem.optString("itemID", "").length() > 0) return true;
                JSONObject nestedRoot = document.optJSONObject("rootItem");
                if (nestedRoot != null && nestedRoot.optString("itemID", "").length() > 0) return true;
            }
        }
        return false;
    }

    private static String encode(String value) throws IOExceptionLike {
        try { return URLEncoder.encode(value, "UTF-8"); }
        catch (UnsupportedEncodingException impossible) { throw new IOExceptionLike("UTF-8 is unavailable", impossible); }
    }

    static final class IOExceptionLike extends Exception {
        IOExceptionLike(String message) { super(message == null ? "Workshop request failed" : message); }
        IOExceptionLike(String message, Throwable cause) { super(message == null ? "Workshop request failed" : message, cause); }
    }
}
