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
        public float start; public float end; public float fadeIn; public float fadeOut; public float rise;
    }

    static readonly List<Span> spans = new List<Span>();
    static readonly List<Buzz> buzzes = new List<Buzz>();
    static readonly List<string> nodeNames = new List<string>();

    static Mesh quadMesh;
    static Mesh sphereMesh;

    public static void Build() { Run(BuildTarget.Android, "out"); }

    public static void BuildWindows() { Run(BuildTarget.StandaloneWindows64, "out-win"); }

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

        // Show lengths (seconds)
        const float end = 128.0f;
        const float hideFrom = 0.2f;
        const float hideTo = 126.6f;

        var root = new GameObject("show");
        nodeNames.Add("show");

        // Sky dome
        var skyMat = MakeMaterial("NewYearSky", "Blooded/NewYearSky");
        skyMat.SetFloat("_Exposure", 1.0f);
        var sky = AddMeshObject(root.transform, "sky", sphereMesh, skyMat);
        sky.transform.localPosition = new Vector3(0f, 1.5f, 0f);
        sky.transform.localScale = new Vector3(700f, 700f, 700f);
        nodeNames.Add("sky");

        var cards = new List<CardDef>
        {
            new CardDef { node = "intro", tex = "card_intro", w = 7.4f, h = 3.17f, pos = new Vector3(0f, 5.2f, 8.5f), start = 0.15f, end = 3.0f, fadeIn = 0.5f, fadeOut = 0.4f, rise = 0.10f },
            new CardDef { node = "title", tex = "card_title", w = 12.0f, h = 6.32f, pos = new Vector3(0f, 6.8f, 13.5f), start = 13.0f, end = 21.0f, fadeIn = 0.65f, fadeOut = 0.6f, rise = 0.10f },
            new CardDef { node = "bloodbot", tex = "card_bloodbot", w = 9.2f, h = 4.65f, pos = new Vector3(0f, 6.4f, 11.5f), start = 21.0f, end = 33.0f, fadeIn = 0.55f, fadeOut = 0.5f, rise = 0.10f },
            new CardDef { node = "inventions", tex = "card_inventions", w = 9.2f, h = 4.65f, pos = new Vector3(0f, 6.4f, 11.5f), start = 33.0f, end = 45.0f, fadeIn = 0.55f, fadeOut = 0.5f, rise = 0.10f },
            new CardDef { node = "carmode", tex = "card_carmode", w = 9.2f, h = 4.65f, pos = new Vector3(0f, 6.4f, 11.5f), start = 45.0f, end = 57.0f, fadeIn = 0.55f, fadeOut = 0.5f, rise = 0.10f },
            new CardDef { node = "community", tex = "card_community", w = 9.2f, h = 4.65f, pos = new Vector3(0f, 6.4f, 11.5f), start = 57.0f, end = 69.0f, fadeIn = 0.55f, fadeOut = 0.5f, rise = 0.10f },
            new CardDef { node = "menu", tex = "card_menu", w = 9.2f, h = 4.65f, pos = new Vector3(0f, 6.4f, 11.5f), start = 69.0f, end = 81.0f, fadeIn = 0.55f, fadeOut = 0.5f, rise = 0.10f },
            new CardDef { node = "year2027", tex = "card_2027", w = 9.8f, h = 5.62f, pos = new Vector3(0f, 6.6f, 12.0f), start = 81.0f, end = 93.0f, fadeIn = 0.7f, fadeOut = 0.6f, rise = 0.10f },
            new CardDef { node = "happy", tex = "card_happy", w = 12.6f, h = 6.63f, pos = new Vector3(0f, 6.9f, 13.0f), start = 93.0f, end = 109.0f, fadeIn = 0.35f, fadeOut = 0.8f, rise = 0.18f },
            new CardDef { node = "thanks", tex = "card_thanks", w = 12.0f, h = 6.32f, pos = new Vector3(0f, 6.9f, 12.5f), start = 109.0f, end = 125.0f, fadeIn = 0.8f, fadeOut = 0.9f, rise = 0.10f },
        };

        // Countdown digits 10..1 from t=3 to t=13
        for (int n = 10; n >= 1; n--)
        {
            float start = 3.0f + (10 - n);
            float endT = start + 1.0f;
            var d = new CardDef { node = "digit" + n, tex = "digit" + n, w = 3.3f, h = 3.3f, pos = new Vector3(0f, 6.3f, 9.5f), start = start, end = endT, fadeIn = 0.14f, fadeOut = 0.2f, rise = 0.28f };
            MakeCard(root.transform, d);
        }
        foreach (var c in cards) MakeCard(root.transform, c);

        // Haptics
        for (int k = 0; k < 10; k++)
            buzzes.Add(new Buzz { time = 3.0f + k, strength = 0.15f + 0.03f * k, seconds = 0.08f });
        foreach (float t in new float[] { 21f, 33f, 45f, 57f, 69f, 81f })
            buzzes.Add(new Buzz { time = t, strength = 0.35f, seconds = 0.12f });
        buzzes.Add(new Buzz { time = 13.0f, strength = 0.9f, seconds = 0.35f });
        buzzes.Add(new Buzz { time = 93.0f, strength = 1.0f, seconds = 0.45f });
        buzzes.Add(new Buzz { time = 109.0f, strength = 0.4f, seconds = 0.15f });
        buzzes.Add(new Buzz { time = 125.0f, strength = 0.3f, seconds = 0.15f });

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
            EditorApplication.Exit(2);
            return;
        }
        Debug.Log("NEWYEAR_BUILD_OK target=" + target + " " + string.Join(",", manifest.GetAllAssetBundles()) + " size=" + new FileInfo(Path.Combine(outDir, "quest-1.bundle")).Length);

        // Verify the bundle loads and has the expected assets
        var ab = AssetBundle.LoadFromFile(Path.Combine(outDir, "quest-1.bundle"));
        if (ab == null)
        {
            Debug.Log("NEWYEAR_VERIFY_FAILED no bundle");
            EditorApplication.Exit(3);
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
        EditorApplication.Exit(0);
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
            Debug.Log("NEWYEAR_BUILD_FAILED missing shader " + shaderName);
            EditorApplication.Exit(4);
        }
        var mat = new Material(shader);
        mat.name = name;
        AssetDatabase.CreateAsset(mat, path);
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
