<#
.SYNOPSIS
  Compiles data/shaders/*.hlsl to SPIR-V for the Vulkan backend.
.DESCRIPTION
  Vulkan builds load precompiled SPIR-V (there is no runtime DXC on Android), so every
  entry point is compiled offline to data/shaders/spv/<File>_<Entry>.spv, which is the name
  ShaderVulkan::CompileShader(path, entry, target) looks up.

  Entry points are discovered by name: a function whose name starts with VS, PS or CS
  (VSMain, PSMain, PSShadowMain, CSMain, ...) is compiled as vs_6_0 / ps_6_0 / cs_6_0.

  Register mapping (must match Renderer/vulkan/PipelineVulkan.cpp): b# -> binding #,
  t# -> binding 16+#, s# -> binding 24+#, u# -> binding 32+#, all in set 0. Without the
  shifts DXC puts b0, t0 and s0 on the same binding.

  Uses the Vulkan SDK's dxc (VULKAN_SDK). Incremental: a .spv is rebuilt only when its .hlsl
  is newer (or this script is). Run by the Renderer project's pre-build step in the Vulkan
  configurations; can also be run by hand. Exit code 1 on any compile error.
.EXAMPLE
  ./build/compile-shaders-spirv.ps1
.EXAMPLE
  ./build/compile-shaders-spirv.ps1 -Force
#>
[CmdletBinding()]
param(
    [switch] $Force
)
$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$srcDir = Join-Path $repoRoot 'data/shaders'
$outDir = Join-Path $srcDir 'spv'

if (-not $env:VULKAN_SDK) { Write-Error 'VULKAN_SDK is not set (install the LunarG Vulkan SDK)'; exit 1 }
$dxc = Join-Path $env:VULKAN_SDK 'Bin/dxc.exe'
if (-not (Test-Path $dxc)) { Write-Error "dxc not found at $dxc"; exit 1 }

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$scriptTime = (Get-Item $PSCommandPath).LastWriteTimeUtc

$stages = @{ 'VS' = 'vs_6_0'; 'PS' = 'ps_6_0'; 'CS' = 'cs_6_0' }
$compiled = 0; $upToDate = 0; $failed = 0

foreach ($file in Get-ChildItem -Path $srcDir -Filter '*.hlsl') {
    $text = Get-Content $file.FullName -Raw
    $entries = [regex]::Matches($text, '(?m)^\s*[\w<>]+\s+((VS|PS|CS)\w*)\s*\(') | ForEach-Object {
        [pscustomobject]@{ Name = $_.Groups[1].Value; Stage = $stages[$_.Groups[2].Value] }
    } | Sort-Object Name -Unique

    foreach ($entry in $entries) {
        $out = Join-Path $outDir ("{0}_{1}.spv" -f $file.BaseName, $entry.Name)
        if (-not $Force -and (Test-Path $out)) {
            $outTime = (Get-Item $out).LastWriteTimeUtc
            if ($outTime -ge $file.LastWriteTimeUtc -and $outTime -ge $scriptTime) { $upToDate++; continue }
        }

        $dxcArgs = @(
            '-spirv', '-fspv-target-env=vulkan1.3',
            '-fvk-b-shift', '0', '0', '-fvk-t-shift', '16', '0', '-fvk-s-shift', '24', '0', '-fvk-u-shift', '32', '0',
            '-T', $entry.Stage, '-E', $entry.Name, '-Fo', $out, $file.FullName
        )
        $output = & $dxc @dxcArgs 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Host ("SPIR-V: FAILED {0} [{1}]" -f $file.Name, $entry.Name)
            $output | ForEach-Object { Write-Host "  $_" }
            if (Test-Path $out) { Remove-Item $out }
            $failed++
        }
        else {
            $compiled++
        }
    }
}

Write-Host ("SPIR-V: {0} compiled, {1} up to date, {2} failed -> {3}" -f $compiled, $upToDate, $failed, $outDir)
if ($failed -gt 0) { exit 1 }
exit 0
