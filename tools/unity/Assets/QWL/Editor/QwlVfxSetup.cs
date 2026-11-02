// The project's one-time setup, run before every build (cheap when done):
// URP as the pipeline (HDR, depth texture: VFX Essential's soft particles),
// the effect textures imported as the shader wants them, and the look the
// captures go through (bloom, neutral tonemapping).
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

public static class QwlVfxSetup
{
    public const string Root = "Assets/QWL";
    public const string Textures = Root + "/Textures";
    const string PipelinePath = Root + "/Settings/QWL_URP.asset";
    const string RendererPath = Root + "/Settings/QWL_Renderer.asset";
    const string ProfilePath = Root + "/Settings/QWL_Look.asset";
    const string PostDataPath = "Packages/com.unity.render-pipelines.universal/Runtime/Data/PostProcessData.asset";

    public static void Ensure()
    {
        EnsureFolder(Root + "/Settings");
        EnsureFolder(Root + "/Materials");
        EnsureFolder(Root + "/Effects");
        Pipeline();
        ImportTextures();
        Look();
        AssetDatabase.SaveAssets();
    }

    public static void EnsureFolder(string path)
    {
        if (AssetDatabase.IsValidFolder(path)) return;
        int cut = path.LastIndexOf('/');
        EnsureFolder(path.Substring(0, cut));
        AssetDatabase.CreateFolder(path.Substring(0, cut), path.Substring(cut + 1));
    }

    static void Pipeline()
    {
        var asset = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>(PipelinePath);
        if (asset == null)
        {
            var data = ScriptableObject.CreateInstance<UniversalRendererData>();
            AssetDatabase.CreateAsset(data, RendererPath);
            asset = UniversalRenderPipelineAsset.Create(data);
            AssetDatabase.CreateAsset(asset, PipelinePath);
        }
        // a renderer made from code has no post-process shaders: no bloom, no tonemapping
        var renderer = AssetDatabase.LoadAssetAtPath<UniversalRendererData>(RendererPath);
        if (renderer.postProcessData == null)
        {
            renderer.postProcessData = AssetDatabase.LoadAssetAtPath<PostProcessData>(PostDataPath);
            if (renderer.postProcessData == null) throw new System.Exception("qwl: no " + PostDataPath);
            EditorUtility.SetDirty(renderer);
        }
        asset.supportsHDR = true;
        asset.supportsCameraDepthTexture = true;
        // the captures keep alpha (smoke covers what's below it in the client): an HDR buffer
        // with an alpha channel, and post-processing that passes it through
        asset.hdrColorBufferPrecision = HDRColorBufferPrecision._64Bits;
        var so = new SerializedObject(asset);   // no setter for it: the serialized field
        so.FindProperty("m_AllowPostProcessAlphaOutput").boolValue = true;
        so.ApplyModifiedPropertiesWithoutUndo();
        EditorUtility.SetDirty(asset);
        GraphicsSettings.defaultRenderPipeline = asset;
        for (int i = 0; i < QualitySettings.names.Length; i++)
        {
            QualitySettings.SetQualityLevel(i, false);
            QualitySettings.renderPipeline = asset;
        }
    }

    // Repeat everywhere (the shader's per-material Wrap Mode needs it), no
    // compression; the noises are data, not colour.
    static void ImportTextures()
    {
        foreach (var guid in AssetDatabase.FindAssets("t:Texture2D", new[] { Textures }))
        {
            string path = AssetDatabase.GUIDToAssetPath(guid);
            var ti = (TextureImporter)AssetImporter.GetAtPath(path);
            bool data = path.Contains("T_Noise") || path.Contains("T_Cells");
            if (ti.wrapMode == TextureWrapMode.Repeat && ti.sRGBTexture == !data && ti.textureCompression == TextureImporterCompression.Uncompressed) continue;
            ti.wrapMode = TextureWrapMode.Repeat;
            ti.sRGBTexture = !data;
            ti.alphaSource = TextureImporterAlphaSource.FromInput;
            ti.textureCompression = TextureImporterCompression.Uncompressed;
            ti.mipmapEnabled = true;
            ti.SaveAndReimport();
        }
    }

    public static VolumeProfile Look()
    {
        var profile = AssetDatabase.LoadAssetAtPath<VolumeProfile>(ProfilePath);
        if (profile != null) return profile;
        profile = ScriptableObject.CreateInstance<VolumeProfile>();
        AssetDatabase.CreateAsset(profile, ProfilePath);
        var bloom = profile.Add<Bloom>(true);
        bloom.threshold.Override(0.85f);
        bloom.intensity.Override(1.1f);
        bloom.scatter.Override(0.72f);
        bloom.highQualityFiltering.Override(true);
        var tone = profile.Add<Tonemapping>(true);
        tone.mode.Override(TonemappingMode.Neutral);
        foreach (var c in profile.components) AssetDatabase.AddObjectToAsset(c, profile);
        EditorUtility.SetDirty(profile);
        return profile;
    }

    public static Texture2D Tex(string name)
    {
        var t = AssetDatabase.LoadAssetAtPath<Texture2D>(Textures + "/" + name + ".png");
        if (t == null) throw new System.Exception("qwl: no texture " + name);
        return t;
    }
}
