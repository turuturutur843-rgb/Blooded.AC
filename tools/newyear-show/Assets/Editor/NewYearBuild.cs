using UnityEditor;
using UnityEngine;
using System.Collections.Generic;
using System.IO;
using System.Text;

public static class NewYearBuild
{
    struct Span { public int node; public float from; public float to; }
    struct Buzz { public float time; public float strength; public float seconds; }
    struct CardDef {
        public string node; public string tex; public float w; public float h; public Vector3 pos;
        public float start; public float end; public float fadeIn; public float fadeOut; public float rise; public float punch;
    }

    static readonly List<Span> spans = new List<Span>();
    static readonly List<Buzz> buzzes = new List<Buzz>();
    static readonly List<string> nodeNames = new List<string>();

    // Second of the show that lands on real midnight. Must match NEWYEAR_PRE_SECONDS in server/server.py
    public const float Midnight = 150.0f;

    static Mesh quadMesh;
    static Mesh sphereMesh;

    [MenuItem("Blooded/Build New Year Android Bundle")]
    public static void Build() { Run(BuildTarget.Android, "out"); }

    [MenuItem("Blooded/Build New Year Windows Bundle")]
    public static void BuildWindows() { Run(BuildTarget.StandaloneWindows64, "out-win"); }

    static void ExitIfBatch(int code)
    {
        if (Application.isBatchMode)
            EditorApplication.Exit(code);
    }

    static void Run(BuildTarget target, string outName)
    {
        string project = Directory.GetCurrentDirectory();
        string outDir = Path.Combine(project, outName);
        Directory.CreateDirectory(outDir);

        spans.Clear();
        buzzes.Clear();
        nodeNames.Clear();

        AssetDatabase.Refresh();
        ConfigureTextures();
        EnsureMeshes();

        // Show clock (seconds). The server starts the show so that second `Midnight` lands on real
        // midnight, so everything before it is the pre-show and everything after it is the party.
        const float end = Midnight + 64.0f;
        const float hideFrom = 0.2f;
        const float hideTo = end - 1.4f;

        var root = new GameObject("show");
        nodeNames.Add("show");

        // Night sky dome (stars, galaxy, moon, lake, skyline and all the fireworks)
        var skyMat = MakeMaterial("NewYearSky", "Blooded/NewYearSky");
        skyMat.SetFloat("_Exposure", 1.0f);
        skyMat.SetFloat("_Midnight", Midnight);
        EditorUtility.SetDirty(skyMat);
        var sky = AddMeshObject(root.transform, "sky", sphereMesh, skyMat);
        sky.transform.localPosition = new Vector3(0f, 1.5f, 0f);
        sky.transform.localScale = new Vector3(700f, 700f, 700f);
        nodeNames.Add("sky");

        // Confetti dome: a small transparent sphere around the player, only active after midnight
        var confMat = MakeMaterial("NewYearConfetti", "Blooded/NewYearConfetti");
        confMat.SetFloat("_Midnight", Midnight);
        confMat.SetFloat("_Stop", end - 2.0f);
        EditorUtility.SetDirty(confMat);
        var conf = AddMeshObject(root.transform, "confetti", sphereMesh, confMat);
        conf.transform.localPosition = new Vector3(0f, 1.5f, 0f);
        conf.transform.localScale = new Vector3(9f, 9f, 9f);
        conf.SetActive(false);
        nodeNames.Add("confetti");
        spans.Add(new Span { node = nodeNames.Count - 1, from = Midnight - 0.2f, to = end - 1.6f });

        // Countdown digits 10..1, the last ten seconds before midnight
        for (int n = 10; n >= 1; n--)
        {
            float start = Midnight - 10.0f + (10 - n);
            var d = new CardDef { node = "digit" + n, tex = "digit" + n, w = 3.3f, h = 3.3f, pos = new Vector3(0f, 6.3f, 9.5f), start = start, end = start + 1.0f, fadeIn = 0.14f, fadeOut = 0.2f, rise = 0.28f };
            MakeCard(root.transform, d);
        }

        foreach (var c in CardList()) MakeCard(root.transform, c);

        // Live clock: label above, MM:SS below, both pinned to the real countdown
        MakeCard(root.transform, new CardDef { node = "clocklabel", tex = "card_clocklabel", w = 4.6f, h = 0.66f, pos = new Vector3(0f, 3.55f, 10.8f), start = 0.3f, end = Midnight + 2.4f, fadeIn = 0.9f, fadeOut = 1.2f, rise = 0.12f });
        MakeClock(root.transform);

        // Haptics
        for (int k = 0; k < 10; k++)
            buzzes.Add(new Buzz { time = Midnight - 10.0f + k, strength = 0.15f + 0.03f * k, seconds = 0.08f });
        foreach (float t in HighlightStarts())
            buzzes.Add(new Buzz { time = t, strength = 0.30f, seconds = 0.10f });
        buzzes.Add(new Buzz { time = OwnerStart, strength = 0.45f, seconds = 0.18f });   // the owner card
        buzzes.Add(new Buzz { time = ThanksStart, strength = 0.35f, seconds = 0.15f });  // thanks to the community
        buzzes.Add(new Buzz { time = Midnight, strength = 1.0f, seconds = 0.45f });
        // Midnight chime: strokes 2..12 of the bell on every beat (gen_music.py), fading out
        for (int k = 1; k < 12; k++)
            buzzes.Add(new Buzz { time = Midnight + 0.5f * k, strength = 0.55f - 0.03f * k, seconds = 0.08f });
        buzzes.Add(new Buzz { time = Midnight + 2.2f, strength = 0.35f, seconds = 0.20f }); // 2027 written in the sky
        buzzes.Add(new Buzz { time = Midnight + 8.0f, strength = 0.4f, seconds = 0.15f });
        buzzes.Add(new Buzz { time = Midnight + 10.0f, strength = 0.25f, seconds = 0.12f }); // Auld Lang Syne, verse 1
        buzzes.Add(new Buzz { time = Midnight + 26.0f, strength = 0.35f, seconds = 0.15f }); // verse 2, full band
        buzzes.Add(new Buzz { time = Midnight + 42.0f, strength = 0.7f, seconds = 0.25f });  // finale
        buzzes.Add(new Buzz { time = Midnight + 52.0f, strength = 0.8f, seconds = 0.30f });  // final chord (last burst is at +51.2)
        buzzes.Add(new Buzz { time = Midnight + 60.0f, strength = 0.3f, seconds = 0.15f });
        buzzes.Sort((x, y) => x.time.CompareTo(y.time));

        // Timeline bytes
        byte[] timeline = BuildTimeline(end, hideFrom, hideTo);
        File.WriteAllBytes("Assets/timeline.bytes", timeline);
        AssetDatabase.ImportAsset("Assets/timeline.bytes", ImportAssetOptions.ForceUpdate);

        // Save prefab
        PrefabUtility.SaveAsPrefabAsset(root, "Assets/Show.prefab");
        Object.DestroyImmediate(root);
        AssetDatabase.SaveAssets();
        AssetDatabase.Refresh();

        var build = new AssetBundleBuild
        {
            assetBundleName = "quest-1.bundle",
            assetNames = new[] { "Assets/Show.prefab", "Assets/timeline.bytes" }
        };
        var manifest = BuildPipeline.BuildAssetBundles(outDir, new[] { build }, BuildAssetBundleOptions.ChunkBasedCompression, target);
        if (manifest == null)
        {
            Debug.Log("NEWYEAR_BUILD_FAILED");
            ExitIfBatch(2);
            return;
        }
        Debug.Log("NEWYEAR_BUILD_OK target=" + target + " " + string.Join(",", manifest.GetAllAssetBundles()) + " size=" + new FileInfo(Path.Combine(outDir, "quest-1.bundle")).Length);

        // Verify the bundle loads and has the expected assets
        var ab = AssetBundle.LoadFromFile(Path.Combine(outDir, "quest-1.bundle"));
        if (ab == null)
        {
            Debug.Log("NEWYEAR_VERIFY_FAILED no bundle");
            ExitIfBatch(3);
            return;
        }
        var show = ab.LoadAsset<GameObject>("show");
        var tl = ab.LoadAsset<TextAsset>("timeline");
        Debug.Log("NEWYEAR_VERIFY show=" + (show != null) + " timeline=" + (tl != null ? tl.bytes.Length.ToString() : "null") + " nodes=" + (show != null ? show.GetComponentsInChildren<Transform>(true).Length : 0));
        if (show != null)
        {
            foreach (var t in show.GetComponentsInChildren<Transform>(true))
            {
                var r = t.GetComponent<Renderer>();
                if (r == null) continue;
                var m = r.sharedMaterial;
                Debug.Log("NEWYEAR_NODE " + t.name + " mat=" + (m ? m.name : "null") + " shader=" + (m && m.shader ? m.shader.name : "null") + " supported=" + (m && m.shader ? m.shader.isSupported.ToString() : "false"));
            }
        }
        ab.Unload(true);
        Debug.Log("NEWYEAR_DONE");
        ExitIfBatch(0);
    }

    // Cards of the show: intro, countdown, midnight, best of Blooded.AC, owner, thanks. Edit this list to change the show.
    static List<CardDef> CardList()
    {
        var list = new List<CardDef>();
        // Intro with the live clock while the sky warms up, then GET READY, then the countdown digits (added in Run)
        list.Add(Card("intro", "card_intro", 7.4f, 3.17f, new Vector3(0f, 5.2f, 8.5f), 0.15f, 12.0f, 0.5f, 0.4f));
        list.Add(Card("year2027", "card_2027", 9.8f, 5.62f, new Vector3(0f, 6.6f, 12.0f), GetReadyStart, Midnight - 10.5f, 0.7f, 0.6f));
        // Midnight, hard cut into the edit at 160
        list.Add(Card("happy", "card_happy", 12.6f, 6.63f, new Vector3(0f, 6.9f, 13.0f), Midnight, SlideStart, 0.35f, 0.08f, 0.18f));
        // The edit, all cuts on the 120 BPM beat grid (0.5 s). Round 1: eight slides, 2 s each, 160 to 176.
        string[] names = { "fly", "items", "themes", "emotes", "plugins", "search", "bot", "more" };
        for (int i = 0; i < SlideCount; i++)
        {
            float t0 = SlideStart + i * SlideLength;
            list.Add(Card("slide" + (i + 1), "card_s" + (i + 1) + "_" + names[i], 8.9f, 5.0f, new Vector3(0f, 6.65f, 11.5f), t0, t0 + SlideLength, 0.05f, 0.05f, 0.0f, (i % 2 == 0) ? 1f : -1f));
        }
        // Round 2: the same eight again, 1 s each, 176 to 184 (rapid-fire recap)
        for (int i = 0; i < SlideCount; i++)
        {
            float t0 = FastStart + i * FastLength;
            list.Add(Card("fast" + (i + 1), "card_s" + (i + 1) + "_" + names[i], 8.9f, 5.0f, new Vector3(0f, 6.65f, 11.5f), t0, t0 + FastLength, 0.04f, 0.04f, 0.0f, (i % 2 == 0) ? -1.3f : 1.3f));
        }
        // Title slam, 184 to 190.5
        list.Add(Card("title", "card_title", 12.0f, 6.32f, new Vector3(0f, 6.9f, 12.5f), TitleStart, OwnerStart, 0.05f, 0.05f, 0.0f, 1.6f));
        // THE OWNER OF BLOODED.AC with BLOODEDVR under it, then the thanks to the community
        list.Add(Card("owner", "card_owner", 11.4f, 6.0f, new Vector3(0f, 6.8f, 12.5f), OwnerStart, ThanksStart + 0.4f, 0.08f, 0.8f, 0.0f, 1.6f));
        list.Add(Card("thanks", "card_thanks", 12.0f, 6.32f, new Vector3(0f, 6.9f, 12.5f), ThanksStart, Midnight + 62.5f, 0.12f, 0.9f, 0.0f, 1.2f));
        return list;
    }

    // The edit after midnight (keep in sync with gen_music.py and the beat flashes in Sky.shader)
    const int SlideCount = 8;
    const float SlideLength = 2.0f;
    const float FastLength = 1.0f;
    const float SlideStart = Midnight + 10.0f;                      // 160
    const float FastStart = SlideStart + SlideCount * SlideLength;  // 176
    const float TitleStart = FastStart + SlideCount * FastLength;   // 184
    const float OwnerStart = Midnight + 40.5f;                      // 190.5
    const float ThanksStart = OwnerStart + 13.0f;                   // 203.5
    const float GetReadyStart = 128.0f;

    static float[] HighlightStarts()
    {
        var t = new List<float>();
        for (int i = 0; i < SlideCount; i++) t.Add(SlideStart + i * SlideLength);
        for (int i = 0; i < SlideCount; i++) t.Add(FastStart + i * FastLength);
        t.Add(TitleStart);
        return t.ToArray();
    }

    static CardDef Card(string node, string tex, float w, float h, Vector3 pos, float start, float end, float fadeIn = 0.55f, float fadeOut = 0.5f, float rise = 0.10f, float punch = 0f)
    {
        return new CardDef { node = node, tex = tex, w = w, h = h, pos = pos, start = start, end = end, fadeIn = fadeIn, fadeOut = fadeOut, rise = rise, punch = punch };
    }

    static void MakeClock(Transform parent)
    {
        var mat = MakeMaterial("clock", "Blooded/NewYearClock");
        mat.SetTexture("_MainTex", AssetDatabase.LoadAssetAtPath<Texture2D>("Assets/Textures/clock_digits.png"));
        mat.SetFloat("_Midnight", Midnight);
        mat.SetFloat("_Start", 0.3f);
        mat.SetFloat("_Hold", 1.0f);
        EditorUtility.SetDirty(mat);
        var go = AddMeshObject(parent, "clock", quadMesh, mat);
        go.transform.localPosition = new Vector3(0f, 2.45f, 10.8f);
        go.transform.localScale = new Vector3(4.9f, 1.45f, 1f);
        go.SetActive(false);
        nodeNames.Add("clock");
        spans.Add(new Span { node = nodeNames.Count - 1, from = 0.3f, to = Midnight + 2.6f });
    }

    static void MakeCard(Transform parent, CardDef d)
    {
        var mat = MakeMaterial(d.node, "Blooded/NewYearCard");
        mat.SetTexture("_MainTex", AssetDatabase.LoadAssetAtPath<Texture2D>("Assets/Textures/" + d.tex + ".png"));
        mat.SetFloat("_Start", d.start);
        mat.SetFloat("_End", d.end);
        mat.SetFloat("_FadeIn", d.fadeIn);
        mat.SetFloat("_FadeOut", d.fadeOut);
        mat.SetFloat("_Rise", d.rise);
        mat.SetFloat("_Bob", 0.008f);
        mat.SetFloat("_Punch", d.punch);
        EditorUtility.SetDirty(mat);
        var go = AddMeshObject(parent, d.node, quadMesh, mat);
        go.transform.localPosition = d.pos;
        go.transform.localScale = new Vector3(d.w, d.h, 1f);
        go.SetActive(false);
        nodeNames.Add(d.node);
        spans.Add(new Span { node = nodeNames.Count - 1, from = d.start, to = d.end });
    }

    static Material MakeMaterial(string name, string shaderName)
    {
        string path = "Assets/Materials/" + name + ".mat";
        Directory.CreateDirectory("Assets/Materials");
        var shader = Shader.Find(shaderName);
        if (shader == null)
        {
            string message = "NEWYEAR_BUILD_FAILED missing shader " + shaderName;
            Debug.LogError(message);
            ExitIfBatch(4);
            throw new System.InvalidOperationException(message);
        }

        var mat = AssetDatabase.LoadAssetAtPath<Material>(path);
        if (mat == null)
        {
            mat = new Material(shader);
            mat.name = name;
            AssetDatabase.CreateAsset(mat, path);
        }
        else
        {
            mat.shader = shader;
            mat.name = name;
        }
        return mat;
    }

    static GameObject AddMeshObject(Transform parent, string name, Mesh mesh, Material mat)
    {
        var go = new GameObject(name);
        go.transform.SetParent(parent, false);
        var mf = go.AddComponent<MeshFilter>();
        mf.sharedMesh = mesh;
        var mr = go.AddComponent<MeshRenderer>();
        mr.sharedMaterial = mat;
        mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
        mr.receiveShadows = false;
        mr.lightProbeUsage = UnityEngine.Rendering.LightProbeUsage.Off;
        mr.reflectionProbeUsage = UnityEngine.Rendering.ReflectionProbeUsage.Off;
        return go;
    }

    static void ConfigureTextures()
    {
        foreach (string file in Directory.GetFiles("Assets/Textures", "*.png"))
        {
            string path = file.Replace('\\', '/');
            var imp = AssetImporter.GetAtPath(path) as TextureImporter;
            if (imp == null) continue;
            bool changed = false;
            if (!imp.alphaIsTransparency) { imp.alphaIsTransparency = true; changed = true; }
            if (imp.wrapMode != TextureWrapMode.Clamp) { imp.wrapMode = TextureWrapMode.Clamp; changed = true; }
            if (imp.filterMode != FilterMode.Trilinear) { imp.filterMode = FilterMode.Trilinear; changed = true; }
            if (imp.anisoLevel != 4) { imp.anisoLevel = 4; changed = true; }
            if (imp.maxTextureSize != 2048) { imp.maxTextureSize = 2048; changed = true; }
            if (imp.mipmapEnabled != true) { imp.mipmapEnabled = true; changed = true; }
            if (imp.textureCompression != TextureImporterCompression.CompressedHQ) { imp.textureCompression = TextureImporterCompression.CompressedHQ; changed = true; }
            if (changed) imp.SaveAndReimport();
        }
    }

    static void EnsureMeshes()
    {
        Directory.CreateDirectory("Assets/Meshes");
        quadMesh = AssetDatabase.LoadAssetAtPath<Mesh>("Assets/Meshes/CardQuad.asset");
        if (quadMesh == null)
        {
            quadMesh = new Mesh { name = "CardQuad" };
            quadMesh.vertices = new[]
            {
                new Vector3(-0.5f, -0.5f, 0f), new Vector3(0.5f, -0.5f, 0f),
                new Vector3(0.5f, 0.5f, 0f), new Vector3(-0.5f, 0.5f, 0f)
            };
            quadMesh.uv = new[]
            {
                new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(1f, 1f), new Vector2(0f, 1f)
            };
            quadMesh.triangles = new[] { 0, 1, 2, 0, 2, 3 };
            quadMesh.RecalculateBounds();
            AssetDatabase.CreateAsset(quadMesh, "Assets/Meshes/CardQuad.asset");
        }
        sphereMesh = AssetDatabase.LoadAssetAtPath<Mesh>("Assets/Meshes/SkyDome.asset");
        if (sphereMesh == null)
        {
            sphereMesh = BuildSphere(32, 16);
            sphereMesh.name = "SkyDome";
            AssetDatabase.CreateAsset(sphereMesh, "Assets/Meshes/SkyDome.asset");
        }
    }

    static Mesh BuildSphere(int lon, int lat)
    {
        var verts = new List<Vector3>();
        var uvs = new List<Vector2>();
        var tris = new List<int>();
        for (int y = 0; y <= lat; y++)
        {
            float v = (float)y / lat;
            float phi = Mathf.PI * (v - 0.5f);
            for (int x = 0; x <= lon; x++)
            {
                float u = (float)x / lon;
                float theta = 2f * Mathf.PI * u;
                verts.Add(new Vector3(Mathf.Cos(phi) * Mathf.Sin(theta), Mathf.Sin(phi), Mathf.Cos(phi) * Mathf.Cos(theta)));
                uvs.Add(new Vector2(u, v));
            }
        }
        int stride = lon + 1;
        for (int y = 0; y < lat; y++)
        {
            for (int x = 0; x < lon; x++)
            {
                int a = y * stride + x;
                int b = a + stride;
                tris.Add(a); tris.Add(b); tris.Add(a + 1);
                tris.Add(a + 1); tris.Add(b); tris.Add(b + 1);
            }
        }
        var m = new Mesh();
        m.SetVertices(verts);
        m.SetUVs(0, uvs);
        m.SetTriangles(tris, 0);
        m.RecalculateBounds();
        return m;
    }

    static byte[] BuildTimeline(float end, float hideFrom, float hideTo)
    {
        int count = nodeNames.Count;
        uint names = 2166136261u;
        for (int i = 1; i < count; i++)
        {
            names = AddName(names, nodeNames[i]);
        }
        int start = 128 + spans.Count * 12 + buzzes.Count * 12;
        using (var ms = new MemoryStream())
        using (var bw = new BinaryWriter(ms))
        {
            bw.Write(Encoding.ASCII.GetBytes("SSHW"));
            bw.Write((uint)1);
            bw.Write(0f);          // begin
            bw.Write(end);         // end
            bw.Write(hideFrom);
            bw.Write(hideTo);
            bw.Write(0f);          // skipped
            bw.Write(1.0f);        // gravity
            bw.Write((int)count);
            bw.Write(names);
            bw.Write((uint)0);     // tracks
            bw.Write((uint)spans.Count);
            bw.Write((uint)buzzes.Count);
            bw.Write((uint)start);
            bw.Write((uint)0);
            bw.Write((uint)0);
            // words block at offset 64 (no lyrics, board stays hidden)
            bw.Write(2.0f);        // wordsFrom
            bw.Write(2.0f);        // wordsTo
            bw.Write(0f); bw.Write(0f); bw.Write(4f);
            bw.Write(14.45f);
            while (ms.Position < 128) bw.Write((byte)0);
            foreach (var s in spans)
            {
                bw.Write((uint)s.node);
                bw.Write(s.from);
                bw.Write(s.to);
            }
            foreach (var b in buzzes)
            {
                bw.Write(b.time);
                bw.Write(b.strength);
                bw.Write(b.seconds);
            }
            return ms.ToArray();
        }
    }

    static uint AddName(uint names, string name)
    {
        const uint prime = 16777619u;
        foreach (char c in name) names = (names ^ (byte)c) * prime;
        return (names ^ (byte)'/') * prime;
    }
}
