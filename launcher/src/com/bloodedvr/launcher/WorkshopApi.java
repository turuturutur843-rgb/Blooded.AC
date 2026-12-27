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

    static final class DownloadedDocument {
        final String fileName;
        final String json;
        DownloadedDocument(String fileName, String json) {
            this.fileName = fileName;
            this.json = json;
        }
    }

    static List<DownloadedDocument> download(WorkshopProject project) throws IOExceptionLike {
        if (project == null || !project.id.matches("[0-9a-fA-F-]{36}")) throw new IOExceptionLike("Invalid Workshop project");
        String address = BASE + "/api/projects/" + project.id + "/content";
        try {
            JSONObject response = new JSONObject(Files.readApi(address, BASE + "/?project=" + project.id));
            JSONObject data = response.optJSONObject("data");
            if (data == null) data = response;
            JSONObject content = data.optJSONObject("content");
            if (content == null) content = data;
            JSONArray documents = content.optJSONArray("documents");
            List<DownloadedDocument> result = new ArrayList<>();
            if (documents != null) {
                for (int i = 0; i < documents.length(); ++i) {
                    JSONObject document = documents.optJSONObject(i);
                    if (document == null) continue;
                    JSONObject item = document.optJSONObject("root");
                    if (item == null) item = document.optJSONObject("rootItem");
                    if (item == null) item = document.optJSONObject("item");
                    if (item == null && !document.optString("itemID", "").isEmpty()) item = document;
                    if (item == null || item.optString("itemID", "").isEmpty()) continue;
                    JSONObject output = new JSONObject()
                            .put("version", content.optInt("version", 1))
                            .put("rootItem", item);
                    String name = document.optString("filename", "");
                    if (name.isEmpty()) name = document.optString("name", "");
                    if (name.isEmpty()) name = "Invention " + (i + 1);
                    String fileName = safeFileName(name, project.id, i);
                    String json = output.toString();
                    validateSize(json);
                    result.add(new DownloadedDocument(fileName, json));
                }
            }
            if (result.isEmpty()) {
                JSONObject item = content.optJSONObject("rootItem");
                if (item == null) item = content.optJSONObject("item");
                if (item == null && !content.optString("itemID", "").isEmpty()) item = content;
                if (item != null && !item.optString("itemID", "").isEmpty()) {
                    JSONObject output = new JSONObject().put("version", content.optInt("version", 1)).put("rootItem", item);
                    result.add(new DownloadedDocument(project.fileName(), output.toString()));
                }
            }
            if (result.isEmpty()) throw new IOExceptionLike("Workshop content did not contain any supported invention documents");
            return result;
        } catch (JSONException error) {
            throw new IOExceptionLike("Workshop returned invalid content JSON", error);
        } catch (java.io.IOException error) {
            throw new IOExceptionLike(error.getMessage(), error);
        }
    }

    private static void validateSize(String json) throws IOExceptionLike {
        byte[] bytes = json.getBytes(StandardCharsets.UTF_8);
        if (bytes.length == 0 || bytes.length > MAX_BYTES) throw new IOExceptionLike("An invention document is empty or larger than 5 MB");
    }

    private static String safeFileName(String requested, String projectId, int index) {
        String name = requested.replaceAll("[\\\\/:*?\\\"<>|\\p{Cntrl}]", "_").replaceAll("\\s+", " ").trim();
        name = name.replaceAll("(?i)\\.json$", "").replaceAll("[. ]+$", "");
        if (name.length() > 72) name = name.substring(0, 72).trim();
        if (name.isEmpty()) name = "Invention " + (index + 1);
        return name + "-" + projectId.substring(0, 8) + ".json";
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
