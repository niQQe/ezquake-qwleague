// The batch entry tools/qwl_vfx.py runs:
//
//   Unity.exe -batchmode -projectPath <project> -executeMethod QwlVfxCapture.Run
//       -qwlEffect <name> -qwlOut <dir> [-qwlSize 480] [-qwlFrames 60] [-qwlFps 30] [-qwlSeed 7]
//       [-qwlOnly <layer>] [-qwlNoPost]
//
// -qwlOnly keeps one layer of the effect, -qwlNoPost drops bloom and
// tonemapping: to look at one piece by itself while working on it.
//
// Builds the effect from code (saved as a prefab too, to open and poke at in
// the editor), sets it before a camera in a fresh scene and enters play mode,
// where QwlCaptureRunner writes the frames and quits.
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

public static class QwlVfxCapture
{
    // Flat: an orthographic camera down the Z axis, the effect in the XY plane.
    // Ground: a 3/4 perspective onto the XZ ground plane, Y up (shockwaves lie
    // on the floor, smoke rises), aimed at Aim.
    enum View { Flat, Ground }
    static readonly Dictionary<string, (Func<GameObject> build, View view)> Effects = new Dictionary<string, (Func<GameObject>, View)> {
        { "rankup-unity", (QwlRankup.Build, View.Flat) },
        { "explosion", (QwlExplosion.Build, View.Ground) },
        { "lightning", (QwlLightning.Build, View.Ground) },
        { "strike", (QwlStrike.Build, View.Ground) },
    };
    const float FlatSize = 7f;                            // world units across the frame
    static readonly Vector3 GroundEye = new Vector3(0f, 4.6f, -8.8f), Aim = new Vector3(0f, 1.15f, 0f);
    const float GroundFov = 35f;
    const double Timeout = 300;      // seconds before giving up

    public static void Run()
    {
        try
        {
            string name = Arg("-qwlEffect", null);
            if (name == null || !Effects.ContainsKey(name)) throw new Exception("qwl: no effect '" + name + "' (" + string.Join(", ", Effects.Keys) + ")");
            QwlVfxSetup.Ensure();

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var cam = new GameObject("cam").AddComponent<Camera>();
            if (Effects[name].view == View.Flat)
            {
                cam.orthographic = true;
                cam.orthographicSize = FlatSize / 2;
                cam.transform.position = new Vector3(0, 0, -20);
            }
            else
            {
                cam.fieldOfView = GroundFov;
                cam.transform.position = GroundEye;
                cam.transform.LookAt(Aim);
            }
            cam.clearFlags = CameraClearFlags.SolidColor;
            cam.backgroundColor = new Color(0, 0, 0, 0);
            cam.allowHDR = true;
            cam.nearClipPlane = 0.1f;
            cam.farClipPlane = 100f;
            cam.GetUniversalAdditionalCameraData().renderPostProcessing = !Flag("-qwlNoPost");

            var vol = new GameObject("look").AddComponent<Volume>();
            vol.isGlobal = true;
            vol.sharedProfile = QwlVfxSetup.Look();

            var fx = Effects[name].build();
            string only = Arg("-qwlOnly", null);
            if (only != null)
                foreach (Transform layer in fx.transform) layer.gameObject.SetActive(layer.name == only);
            PrefabUtility.SaveAsPrefabAssetAndConnect(fx, QwlVfxSetup.Root + "/Effects/" + name + ".prefab", InteractionMode.AutomatedAction);

            var run = new GameObject("capture").AddComponent<QwlCaptureRunner>();
            run.cam = cam;
            run.effect = fx;
            run.outDir = Arg("-qwlOut", null) ?? throw new Exception("qwl: -qwlOut missing");
            run.size = int.Parse(Arg("-qwlSize", "480"));
            run.frames = int.Parse(Arg("-qwlFrames", "60"));
            run.fps = float.Parse(Arg("-qwlFps", "30"), System.Globalization.CultureInfo.InvariantCulture);
            run.seed = uint.Parse(Arg("-qwlSeed", "7"));

            EditorSceneManager.SaveScene(scene, QwlVfxSetup.Root + "/Capture.unity");
            AssetDatabase.SaveAssets();
            EditorSettings.enterPlayModeOptionsEnabled = true;
            EditorSettings.enterPlayModeOptions = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
            double t0 = EditorApplication.timeSinceStartup;
            EditorApplication.update += () => {
                if (EditorApplication.timeSinceStartup - t0 > Timeout)
                {
                    Debug.LogError("qwl: capture timed out");
                    EditorApplication.Exit(2);
                }
            };
            EditorApplication.EnterPlaymode();
        }
        catch (Exception e)
        {
            Debug.LogError("qwl: " + e);
            EditorApplication.Exit(1);
        }
    }

    static bool Flag(string key)
    {
        return Array.IndexOf(Environment.GetCommandLineArgs(), key) >= 0;
    }

    static string Arg(string key, string fallback)
    {
        var a = Environment.GetCommandLineArgs();
        for (int i = 0; i < a.Length - 1; i++) if (a[i] == key) return a[i + 1];
        return fallback;
    }
}
