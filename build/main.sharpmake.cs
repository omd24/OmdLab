using System;
using Sharpmake;

// Graphics backend as a target fragment, so the solution gets Debug/Release x DX12/Vulkan
// configurations side by side (see Renderer/PlatformMacros.h for how the backend is selected
// at compile time). DX12 configurations keep their original names ("Debug", "Release") and
// output folders; Vulkan ones are "Debug Vulkan" / "Release Vulkan" in bin/<opt>_vulkan_win64.
[Fragment, Flags]
public enum GfxBackend
{
    DX12 = 1 << 0,
    Vulkan = 1 << 1,
}

public class BaseTarget : ITarget
{
    public Platform Platform;
    public DevEnv DevEnv;
    public Optimization Optimization;
    public GfxBackend GfxBackend;

    public BaseTarget() { }

    public BaseTarget(Platform platform, DevEnv devEnv, Optimization optimization, GfxBackend gfxBackend)
    {
        Platform = platform;
        DevEnv = devEnv;
        Optimization = optimization;
        GfxBackend = gfxBackend;
    }

    public static BaseTarget All()
    {
        return new BaseTarget(Platform.win64, DevEnv.vs2022, Optimization.Debug | Optimization.Release, GfxBackend.DX12 | GfxBackend.Vulkan);
    }

    // Configuration name as Visual Studio shows it.
    public string ConfigName
    {
        get { return GfxBackend == GfxBackend.DX12 ? Optimization.ToString() : Optimization.ToString() + " " + GfxBackend.ToString(); }
    }

    // Output folder stem: "debug_win64" (DX12, unchanged) or "debug_vulkan_win64".
    public string OutputStem
    {
        get
        {
            string opt = Optimization.ToString().ToLowerInvariant();
            return GfxBackend == GfxBackend.DX12 ? opt + "_win64" : opt + "_vulkan_win64";
        }
    }
}

// Vulkan SDK, located through the VULKAN_SDK environment variable its installer sets.
// Only the Vulkan configurations need it; generation fails with a clear message if it is
// missing, rather than producing projects that fail later with missing headers.
public static class VulkanSdk
{
    public static string Root
    {
        get
        {
            string root = System.Environment.GetEnvironmentVariable("VULKAN_SDK");
            if (string.IsNullOrEmpty(root))
            {
                throw new Error("VULKAN_SDK is not set - install the LunarG Vulkan SDK (see local/PORT_VULKAN_ANDROID.md)");
            }
            return root;
        }
    }
}

// DirectX Agility SDK, pulled in via NuGet rather than vendored under
// thirdParty/, since Sharpmake's native NuGet support (ReferencesByNuGetPackage)
// restores it under the gitignored projects/ folder like everything else
// Sharpmake generates. Version string is the NuGet package version; the
// exported D3D12SDKVersion in Game/main.cpp must match its middle component
// (e.g. "1.619.5" -> 619) or D3D12CreateDevice fails.
public static class AgilitySdk
{
    public const string NuGetVersion = "1.619.5";
    public const string SdkPath = @".\D3D12\\";
}

// DirectX Shader Compiler, also via NuGet (same reasoning as AgilitySdk above).
public static class Dxc
{
    public const string NuGetVersion = "1.9.2607.13";
}

public abstract class OmdLabProjectBase : Project
{
    protected OmdLabProjectBase(string name)
        : base(typeof(BaseTarget))
    {
        Name = name;
        AddTargets(BaseTarget.All());
        SourceRootPath = $@"[project.SharpmakeCsPath]/../src/{name}";
    }

    [Configure]
    public virtual void ConfigureAll(Configuration conf, BaseTarget target)
    {
        conf.Name = target.ConfigName;
        conf.Output = Configuration.OutputType.Lib;
        conf.ProjectPath = @"[project.SharpmakeCsPath]/../projects";

        conf.TargetPath = $@"[project.SharpmakeCsPath]/../bin/{target.OutputStem}";
        conf.IntermediatePath = $@"[project.SharpmakeCsPath]/../tmp/intermediate/{Name}/obj_{target.OutputStem}";

        conf.Options.Add(Options.Vc.Compiler.CppLanguageStandard.CPP20);
        conf.Options.Add(Options.Vc.Compiler.Exceptions.Enable);
        conf.Options.Add(Options.Vc.General.WarningLevel.Level4);
        conf.Options.Add(Options.Vc.Compiler.MultiProcessorCompilation.Enable);
        conf.Options.Add(new Options.Vc.Compiler.DisableSpecificWarnings("4100"));

        conf.Defines.Add("UNICODE", "_UNICODE");
        conf.Defines.Add("_WIN32_WINNT=0x0A00");

        // Global "src" include path, so cross-project includes look like "Renderer/Renderer.h"
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../src");

        if (target.Optimization == Optimization.Debug)
        {
            conf.Defines.Add("OMD_DEBUG");
            conf.Options.Add(Options.Vc.Compiler.RuntimeLibrary.MultiThreadedDebugDLL);
        }
        else
        {
            conf.Defines.Add("OMD_RELEASE");
            conf.Options.Add(Options.Vc.Compiler.RuntimeLibrary.MultiThreadedDLL);
        }

        if (target.Platform == Platform.win64)
        {
            conf.Defines.Add("OMD_WINDOWS");
        }

        // Graphics backend selection - see Renderer/PlatformMacros.h.
        // Global so every project's headers agree on which backend is active. Each backend's
        // source folder (and its ImGui renderer backend) is excluded from the other's build.
        if (target.GfxBackend == GfxBackend.DX12)
        {
            conf.Defines.Add("OMD_GFX_DX12");
            conf.SourceFilesBuildExcludeRegex.Add(@"[\\/]Renderer[\\/]vulkan[\\/]");
        }
        else
        {
            conf.Defines.Add("OMD_GFX_VULKAN");
            conf.SourceFilesBuildExcludeRegex.Add(@"[\\/]Renderer[\\/]dx12[\\/]");
            conf.SourceFilesBuildExcludeRegex.Add(@"imgui_impl_dx12\.cpp$");
            conf.IncludePaths.Add(System.IO.Path.Combine(VulkanSdk.Root, "Include"));
        }

        // Gates developer-only tooling (ImGui and everything built on it: the "Renderer Debug"
        // window, DebugDrawPass, LocalTestScene, Game's own debug UI/collision test rig) -
        // orthogonal to OMD_DEBUG/OMD_RELEASE on purpose, since those are about optimization
        // level/CRT, not feature availability (an optimized Release build that still wants dev
        // tools for perf-testing must stay possible). Unconditional for both configs today,
        // since no third "Shipping" config exists yet - the point is having one flag already
        // wired to flip off later, not a shipping pipeline now.
        conf.Defines.Add("OMD_DEV_TOOLS");

        // Marks intentionally provisional functionality assembled quickly for a demonstration
        // build: opponent behaviour, HUD, hit effects, sound, a special move and game-feel
        // extras. Each guarded path is a known shortcut with a proper replacement (see the
        // TODO(OM) at its site). Undefining this restores the previous behaviour.
        conf.Defines.Add("OMD_PROTOTYPE");
    }
}

[Sharpmake.Generate]
public class Foundation : OmdLabProjectBase
{
    public Foundation() : base("Foundation") { }

    public override void ConfigureAll(Configuration conf, BaseTarget target)
    {
        base.ConfigureAll(conf, target);
        // XInput gamepad polling (Foundation/Input.cpp).
        conf.LibraryFiles.Add("Xinput.lib");
        // WIC (Windows Imaging Component) PNG encoding for Foundation/Image.cpp - used by the
        // dev-only frame-capture harness.
        conf.LibraryFiles.Add("Windowscodecs.lib");
    }
}

[Sharpmake.Generate]
public class Renderer : OmdLabProjectBase
{
    public Renderer() : base("Renderer")
    {
        // Dear ImGui (vendored under thirdParty/imgui/, pinned to v1.92.9b -
        // see thirdParty/imgui/LICENSE.txt) compiles as part of Renderer
        // itself rather than a separate project - contained to Renderer's
        // debug-UI concern, nothing else references it yet.
        AdditionalSourceRootPaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/imgui");
    }

    public override void ConfigureAll(Configuration conf, BaseTarget target)
    {
        base.ConfigureAll(conf, target);
        conf.AddPublicDependency<Foundation>(target);
        if (target.GfxBackend == GfxBackend.DX12)
        {
            conf.LibraryFiles.Add("d3d12.lib", "dxgi.lib");
        }
        else
        {
            conf.LibraryFiles.Add(System.IO.Path.Combine(VulkanSdk.Root, "Lib", "vulkan-1.lib"));

            // HLSL -> SPIR-V, offline (see build/compile-shaders-spirv.ps1). Runs before Renderer
            // builds so data/shaders/spv/ is current whenever a Vulkan game.exe is.
            conf.EventPreBuild.Add(
                @"powershell -NoProfile -ExecutionPolicy Bypass -File ""$(SolutionDir)..\build\compile-shaders-spirv.ps1""");
        }
        conf.ReferencesByNuGetPackage.Add("Microsoft.Direct3D.D3D12", AgilitySdk.NuGetVersion);
        conf.CustomProperties.Add("Microsoft_Direct3D_D3D12_D3D12SDKPath", AgilitySdk.SdkPath);
        conf.ReferencesByNuGetPackage.Add("Microsoft.Direct3D.DXC", Dxc.NuGetVersion);
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/imgui");
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/imgui/backends");
    }
}

[Sharpmake.Generate]
public class Asset : OmdLabProjectBase
{
    public Asset() : base("Asset") { }

    public override void ConfigureAll(Configuration conf, BaseTarget target)
    {
        base.ConfigureAll(conf, target);
        conf.AddPublicDependency<Foundation>(target);

        // cgltf (vendored under thirdParty/cgltf/, pinned to tag v1.15 - see
        // thirdParty/cgltf/LICENSE) is a single header, so it only needs an include path,
        // no AdditionalSourceRootPaths entry like ImGui's - GltfImporter.cpp is the one
        // translation unit that defines CGLTF_IMPLEMENTATION.
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/cgltf");
    }
}

[Sharpmake.Generate]
public class Engine : OmdLabProjectBase
{
    public Engine() : base("Engine") { }

    public override void ConfigureAll(Configuration conf, BaseTarget target)
    {
        base.ConfigureAll(conf, target);
        conf.AddPublicDependency<Foundation>(target);
        conf.AddPublicDependency<Renderer>(target);
        conf.AddPublicDependency<Asset>(target);

        // stb for ModelResources.cpp's Asset-to-Renderer
        // texture-loading glue - Renderer's own Texture::Create takes already-decoded pixels
        // and has no use for an image-decoding library itself.
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/stb");

        // miniaudio (vendored under thirdParty/miniaudio/, pinned to v0.11.22): single header,
        // implementation compiled in Engine/Audio.cpp.
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/miniaudio");

        // EnTT, single header, fully inline/template-based - no _IMPLEMENTATION define needed, unlike cgltf/stb_image.
        conf.IncludePaths.Add(@"[project.SharpmakeCsPath]/../thirdParty/entt");
    }
}

[Sharpmake.Generate]
public class Game : OmdLabProjectBase
{
    public Game() : base("Game") { }

    public override void ConfigureAll(Configuration conf, BaseTarget target)
    {
        base.ConfigureAll(conf, target);
        conf.Output = Configuration.OutputType.Exe;
        conf.TargetPath = $@"[project.SharpmakeCsPath]/../bin/{target.OutputStem}";

        conf.VcxprojUserFile = new Configuration.VcxprojUserFileSettings();
        conf.VcxprojUserFile.LocalDebuggerWorkingDirectory = @"[project.SharpmakeCsPath]/..";

        conf.AddPublicDependency<Engine>(target);
        conf.Options.Add(Options.Vc.Linker.SubSystem.Windows);

        // Redist DLLs (D3D12Core.dll, D3D12SDKLayers.dll) only get copied
        // next to the binary that references the NuGet package directly -
        // Renderer's copy of them (as a static lib) doesn't propagate here.
        conf.ReferencesByNuGetPackage.Add("Microsoft.Direct3D.D3D12", AgilitySdk.NuGetVersion);
        conf.CustomProperties.Add("Microsoft_Direct3D_D3D12_D3D12SDKPath", AgilitySdk.SdkPath);
        conf.ReferencesByNuGetPackage.Add("Microsoft.Direct3D.DXC", Dxc.NuGetVersion);
    }
}

[Sharpmake.Generate]
public class OmdLabSolution : Solution
{
    public OmdLabSolution()
        : base(typeof(BaseTarget))
    {
        Name = "OmdLab";
        AddTargets(BaseTarget.All());
    }

    [Configure]
    public void ConfigureAll(Configuration conf, BaseTarget target)
    {
        conf.Name = target.ConfigName;
        conf.SolutionPath = @"[solution.SharpmakeCsPath]/../projects";
        conf.SolutionFileName = $"OmdLab_{target.Platform}_{target.DevEnv}";

        conf.AddProject<Foundation>(target);
        conf.AddProject<Renderer>(target);
        conf.AddProject<Asset>(target);
        conf.AddProject<Engine>(target);
        conf.AddProject<Game>(target);
    }
}

public static class MainEntry
{
    [Sharpmake.Main]
    public static void SharpmakeMain(Arguments args)
    {
        args.Generate<OmdLabSolution>();
    }
}
