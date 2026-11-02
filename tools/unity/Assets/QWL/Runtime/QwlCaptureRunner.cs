// Plays the effect in the capture scene on a fixed clock (Time.captureDeltaTime:
// every frame exactly 1/fps, whatever the machine) from fixed seeds, renders the
// camera into a square target each frame and writes it as NNNN.png, RGBA as
// rendered over a transparent clear (tools/qwl_vfx.py makes the final alpha).
// Quits the editor when done (tools/qwl_vfx.py waits on that).
using System.IO;
using UnityEngine;

public class QwlCaptureRunner : MonoBehaviour
{
    public Camera cam;
    public GameObject effect;
    public string outDir;
    public int frames = 60;
    public float fps = 30f;
    public int size = 480;
    public uint seed = 7;

    RenderTexture rt;
    Texture2D read;
    int frame = -1;

    void Start()
    {
        Time.captureDeltaTime = 1f / fps;
        rt = new RenderTexture(size, size, 24, RenderTextureFormat.ARGB32, RenderTextureReadWrite.sRGB) { antiAliasing = 4 };
        read = new Texture2D(size, size, TextureFormat.RGBA32, false);
        cam.targetTexture = rt;
        cam.enabled = false;   // rendered by hand, once a frame, below
        uint s = seed;
        foreach (var ps in effect.GetComponentsInChildren<ParticleSystem>(true))
        {
            ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear);
            ps.useAutoRandomSeed = false;
            ps.randomSeed = s++;
        }
        foreach (var ps in effect.GetComponentsInChildren<ParticleSystem>(true)) ps.Play(false);
        Directory.CreateDirectory(outDir);
    }

    void LateUpdate()
    {
        if (++frame >= frames)
        {
            Done(0);
            return;
        }
        cam.Render();
        var was = RenderTexture.active;
        RenderTexture.active = rt;
        read.ReadPixels(new Rect(0, 0, size, size), 0, 0);
        read.Apply(false);
        RenderTexture.active = was;
        File.WriteAllBytes(Path.Combine(outDir, frame.ToString("0000") + ".png"), read.EncodeToPNG());
    }

    static void Done(int code)
    {
#if UNITY_EDITOR
        UnityEditor.EditorApplication.Exit(code);
#else
        Application.Quit(code);
#endif
    }
}
