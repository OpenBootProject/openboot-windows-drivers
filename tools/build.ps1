# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Sasha Kot
<#
Builds unsigned ARM64 driver packages. Each driver is described by a driver.json next to its INF; this script holds
everything the drivers have in common. Works in Windows PowerShell 5.1 and PowerShell 7.

  tools\build.ps1                          every driver
  tools\build.ps1 obtb obatc               some of them
  tools\build.ps1 obhid -Variant debug     a variant named in the driver.json
  tools\build.ps1 -List                    names, versions and variants

-Kit nuget   (default) the pinned packages of tools\kit.json, downloaded once to -KitCache and checked by hash;
             needs Visual Studio or the Build Tools with the ARM64 C++ compiler
-Kit ewdk    the environment of a mounted EWDK (SetupBuildEnv.cmd x86_arm64 was already called)

Result in -Out: <name>\package\ (.sys, .inf, .cat and other installed files), <name>\ (.pdb, .map, test programs),
manifest.json and SHA256SUMS. Nothing is signed.
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(Position = 0, ValueFromRemainingArguments = $true)][string[]]$Driver,
    [string]$Variant = '',
    [string]$Out = 'out',
    [ValidateSet('nuget', 'ewdk')][string]$Kit = 'nuget',
    [string]$KitCache = (Join-Path $env:LOCALAPPDATA 'openboot-wdk'),
    [string]$OpenBoot = 'deps/openboot',
    [string]$Date = '*',
    [string]$PdbAltPath = '%_PDB%',
    [switch]$NoRepro,
    [switch]$List
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2
$root = Split-Path -Parent $PSScriptRoot

function Get-Prop($Object, [string]$Name, $Default = $null) {
    if ($Object.PSObject.Properties[$Name]) { return $Object.$Name }
    return $Default
}

function Read-Json([string]$Path) { Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json }

# Run a tool, show its output, fail on a non-zero exit code.
function Invoke-Tool([string]$Exe, [string[]]$Arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue' # 5.1 turns stderr lines of a native tool into errors
    try { & $Exe @Arguments 2>&1 | ForEach-Object { Write-Host "  $_" } } finally { $ErrorActionPreference = $old }
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path -Leaf $Exe) failed with exit code $LASTEXITCODE" }
}

# "@openboot/x" is a path in the OpenBoot checkout, "@driver/x" is next to the driver.json, anything else is from the root.
function Resolve-Source([string]$Path, [string]$DriverDir) {
    if ($Path.StartsWith('@openboot/')) { $full = Join-Path $script:openbootDir $Path.Substring(10) }
    elseif ($Path.StartsWith('@driver/')) { $full = Join-Path $DriverDir $Path.Substring(8) }
    else { $full = Join-Path $root $Path }
    if (-not (Test-Path $full)) { throw "missing: $full" }
    return $full
}

function Install-Kit([string]$Cache) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $spec = Read-Json (Join-Path $PSScriptRoot 'kit.json')
    New-Item -ItemType Directory -Force $Cache | Out-Null
    $dirs = @{}
    foreach ($p in $spec.packages) {
        $dir = Join-Path $Cache "$($p.id).$($p.version)"
        $dirs[$p.id] = Join-Path $dir 'c'
        $stamp = Join-Path $dir 'complete'
        if ((Test-Path $stamp) -and (Get-Content $stamp) -eq "$($p.sha256) $($p.keep)") { continue }
        $file = "$dir.nupkg"
        Write-Host "kit: $($p.id) $($p.version)"
        $progress = $global:ProgressPreference
        $global:ProgressPreference = 'SilentlyContinue'
        try {
            Invoke-WebRequest -UseBasicParsing -Uri "https://www.nuget.org/api/v2/package/$($p.id)/$($p.version)" -OutFile $file
        } finally { $global:ProgressPreference = $progress }
        $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
        if ($hash -ne $p.sha256) { throw "$file has sha256 $hash, tools\kit.json wants $($p.sha256)" }
        if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
        $zip = [IO.Compression.ZipFile]::OpenRead($file)
        try {
            foreach ($e in $zip.Entries) {
                $name = [Uri]::UnescapeDataString($e.FullName) -replace '/+', '/'
                if ($name.EndsWith('/') -or $e.FullName -notmatch $p.keep) { continue }
                $target = Join-Path $dir $name
                New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
                [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $target, $true)
            }
        } finally { $zip.Dispose() }
        Remove-Item $file
        Set-Content $stamp "$($p.sha256) $($p.keep)"
    }
    $v = $spec.version
    $wdk = $dirs['Microsoft.Windows.WDK.ARM64']; $wdkx = $dirs['Microsoft.Windows.WDK.x64']
    $sdk = $dirs['Microsoft.Windows.SDK.CPP']; $sdka = $dirs['Microsoft.Windows.SDK.CPP.arm64']
    return @{
        Name = "NuGet WDK $($spec.packages[0].version), SDK $($spec.packages[2].version)"
        KmInc = @("$wdk\Include\$v\km", "$wdk\Include\$v\km\crt", "$wdk\Include\$v\shared", "$sdk\Include\$v\shared")
        UmInc = @("$sdk\Include\$v\um", "$wdk\Include\$v\um", "$sdk\Include\$v\shared", "$wdk\Include\$v\shared", "$sdk\Include\$v\ucrt")
        Km = "$wdk\Include\$v\km"; Shared = "$wdk\Include\$v\shared"; SdkShared = "$sdk\Include\$v\shared"
        KmLib = "$wdk\Lib\$v\km\arm64"; UmLib = @("$sdka\um\arm64", "$sdka\ucrt\arm64")
        WdfInc = "$wdk\Include\wdf\kmdf"; WdfLib = "$wdk\Lib\wdf\kmdf\arm64"
        Tools = @("$wdkx\bin\$v\x64", "$wdkx\bin\$v\x86", "$wdkx\tools\$v\x64")
    }
}

function Use-Ewdk {
    if (-not $env:WDKContentRoot) { throw 'no EWDK environment: call SetupBuildEnv.cmd x86_arm64 first' }
    $c = $env:WDKContentRoot.TrimEnd('\'); $v = $env:Version_Number
    return @{
        Name = "EWDK $v"
        KmInc = @("$c\Include\$v\km", "$c\Include\$v\km\crt", "$c\Include\$v\shared")
        UmInc = @("$c\Include\$v\um", "$c\Include\$v\shared", "$c\Include\$v\ucrt")
        Km = "$c\Include\$v\km"; Shared = "$c\Include\$v\shared"; SdkShared = "$c\Include\$v\shared"
        KmLib = "$c\Lib\$v\km\arm64"; UmLib = @("$c\Lib\$v\um\arm64", "$c\Lib\$v\ucrt\arm64")
        WdfInc = "$c\Include\wdf\kmdf"; WdfLib = "$c\Lib\wdf\kmdf\arm64"
        Tools = @("$c\bin\$v\x64", "$c\bin\$v\x86", "$c\Tools\$v\x64")
    }
}

# The ARM64 cross compiler: the current environment when it has one, else the newest Visual Studio with the ARM64 tools.
function Use-Compiler {
    if ((Get-Command armasm64.exe -ErrorAction SilentlyContinue) -and (Get-Command cl.exe -ErrorAction SilentlyContinue)) { return }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw 'no ARM64 compiler in PATH and no Visual Studio found' }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 -property installationPath | Select-Object -First 1
    if (-not $vs) { throw 'Visual Studio has no ARM64 C++ tools' }
    cmd.exe /d /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_arm64 >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
    if (-not (Get-Command armasm64.exe -ErrorAction SilentlyContinue)) { throw 'vcvarsall.bat x64_arm64 gave no ARM64 compiler' }
}

# {sdk} is the package that has the shared headers of the network class extensions: the SDK, which an EWDK has in one tree with the WDK.
function Expand-KitPath([string]$Text, $K) {
    return $Text.Replace('{km}', $K.Km).Replace('{sdk}', $K.SdkShared).Replace('{kmlib}', $K.KmLib)
}

function Build-Driver($D, [string]$DriverDir, [string]$OutDir, $K) {
    if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
    $obj = Join-Path $OutDir 'obj'; $pkg = Join-Path $OutDir 'package'
    New-Item -ItemType Directory -Force $obj, $pkg | Out-Null
    $image = Get-Prop $D 'image' $D.name # the name inside the build; the file is installed under "name"
    $kmdf = Get-Prop $D 'kmdf'
    $defines = @(Get-Prop $D 'defines' @())
    $includes = @(Get-Prop $D 'includes' @() | ForEach-Object { Resolve-Source $_ $DriverDir })
    $common = @('/nologo', '/c', '/kernel', '/X', '/Zi', '/GS-', '/D_ARM64_') + @(Get-Prop $D 'flags' @('/O2'))
    if (-not $NoRepro) { $common += '/Brepro' }
    $libpath = @("/libpath:$($K.KmLib)")
    $inc = @()
    if ($kmdf) {
        $maj, $min = $kmdf.Split('.')
        $common += "/DKMDF_VERSION_MAJOR=$maj", "/DKMDF_VERSION_MINOR=$min"
        $inc += "$($K.WdfInc)\$kmdf"
        $libpath += "/libpath:$($K.WdfLib)\$kmdf"
    }
    $common += $defines | ForEach-Object { "/D$_" }
    $common += $includes | ForEach-Object { '/I', $_ }
    $inc += @(Get-Prop $D 'kitIncludes' @() | ForEach-Object { Expand-KitPath $_ $K }) + $K.KmInc
    $common += $inc | ForEach-Object { '/I', $_ }
    $common += "/Fo$obj\", "/Fd$obj\$image.compile.pdb"

    $objects = @()
    foreach ($g in $D.sources) {
        $files = @($g.files | ForEach-Object { Resolve-Source $_ $DriverDir })
        Invoke-Tool 'cl.exe' ($common + @($g.flags) + $files)
        $objects += $files | ForEach-Object { Join-Path $obj ([IO.Path]::GetFileNameWithoutExtension($_) + '.obj') }
    }
    foreach ($a in @(Get-Prop $D 'asm' @())) { # ksarm64.h is C preprocessor syntax: cl /EP first, then the assembler
        $src = Resolve-Source $a $DriverDir
        $base = Join-Path $obj ([IO.Path]::GetFileNameWithoutExtension($src))
        Invoke-Tool 'cl.exe' @('/nologo', '/EP', '/P', "/Fi$base.i", '/D_ARM64_', '/DARM64', '/I', $K.Shared, '/TC', $src)
        Invoke-Tool 'armasm64.exe' @('-nologo', '-machine', 'ARM64', "$base.i", '-o', "$base.obj")
        $objects += "$base.obj"
    }
    $libpath += @(Get-Prop $D 'kitLibPaths' @() | ForEach-Object { '/libpath:' + (Expand-KitPath $_ $K) })
    $libs = @($D.libs | ForEach-Object { Expand-KitPath $_ $K })
    $entry = if ($kmdf) { 'FxDriverEntry' } else { 'DriverEntry' }
    $link = @('/nologo', '/machine:arm64', '/driver', '/subsystem:native', "/entry:$entry", '/nodefaultlib', '/debug',
        "/out:$obj\$image.sys", "/pdb:$OutDir\$image.pdb", "/pdbaltpath:$PdbAltPath", "/map:$OutDir\$image.map")
    if (-not $NoRepro) { $link += '/Brepro' }
    Invoke-Tool 'link.exe' ($link + @(Get-Prop $D 'linkFlags' @()) + $objects + $libpath + $libs)
    Copy-Item "$obj\$image.sys" "$pkg\$($D.name).sys"

    foreach ($u in @(Get-Prop $D 'userMode' @())) { # programs and libraries beside the driver, static CRT
        $uobj = Join-Path $obj ([IO.Path]::GetFileNameWithoutExtension($u.output))
        New-Item -ItemType Directory -Force $uobj | Out-Null
        $target = if ($u.installed) { $pkg } else { $OutDir }
        $a = @('/nologo') + @($u.flags) + @($u.includes | ForEach-Object { '/I', (Resolve-Source $_ $DriverDir) }) + @($K.UmInc | ForEach-Object { '/I', $_ })
        $a += "/Fo$uobj\", "/Fd$uobj\", "/Fe$uobj\$($u.output)"
        if (-not $NoRepro) { $a += '/Brepro' }
        $a += @($u.files | ForEach-Object { Resolve-Source $_ $DriverDir })
        $a += '/link', '/nologo', '/incremental:no'
        if (-not $NoRepro) { $a += '/Brepro' }
        $a += @($u.linkFlags)
        if (Get-Prop $u 'def') { $a += '/def:' + (Resolve-Source $u.def $DriverDir) }
        $a += @($K.UmLib | ForEach-Object { "/libpath:$_" }) + @($u.libs)
        Invoke-Tool 'cl.exe' $a
        Copy-Item "$uobj\$($u.output)" $target
    }

    $inf = "$pkg\$($D.name).inf"
    Copy-Item (Resolve-Source $D.inf $DriverDir) $inf
    Invoke-Tool 'stampinf.exe' @('-f', $inf, '-d', $Date, '-a', 'arm64', '-v', $D.version)
    Invoke-Tool 'Inf2Cat.exe' @("/driver:$pkg", "/os:$(Get-Prop $D 'os' '10_NI_ARM64,10_GE_ARM64')", '/uselocaltime')
    if (-not (Test-Path "$pkg\$($D.name).cat")) { throw "Inf2Cat made no $($D.name).cat" }
    Test-Inf $inf @(Get-Prop $D 'infErrors' @())
    Remove-Item -Recurse -Force $obj
}

# /u (universal rules) must pass. /w (Windows driver rules) must report exactly the error numbers of "infErrors", normally none.
function Test-Inf([string]$Inf, [string[]]$Expected) {
    Invoke-Tool 'infverif.exe' @('/v', '/u', $Inf)
    $text = & infverif.exe /v /w $Inf 2>&1 | Out-String
    $rc = $LASTEXITCODE
    if ($text -notmatch 'Checked 1 INF') { throw "infverif /w did not check the INF: $text" }
    $found = @([regex]::Matches($text, '(?m)^ERROR\((\d+)\)') | ForEach-Object { $_.Groups[1].Value })
    if (($found -join ',') -ne ($Expected -join ',') -or ($rc -ne 0) -ne ($Expected.Count -gt 0)) {
        throw "infverif /w: exit $rc, errors '$($found -join ',')', expected '$($Expected -join ',')'`n$text"
    }
    $note = if ($Expected.Count) { "only the expected error $($Expected -join ',')" } else { 'valid' }
    Write-Host "  infverif /w: $note"
}

$all = @(Get-ChildItem -Path (Join-Path $root 'drivers') -Recurse -Filter '*driver.json' | Sort-Object FullName | ForEach-Object {
    [pscustomobject]@{ Dir = $_.DirectoryName; Data = Read-Json $_.FullName }
})
if ($List) {
    $all | ForEach-Object {
        $v = Get-Prop $_.Data 'variants'
        [pscustomobject]@{ Name = $_.Data.name; Version = $_.Data.version; Variants = if ($v) { $v.PSObject.Properties.Name -join ' ' } else { '' } }
    } | Format-Table -AutoSize
    return
}
$names = if ($Driver) { $Driver } else { $all | ForEach-Object { $_.Data.name } }
$chosen = foreach ($n in $names) {
    $hit = $all | Where-Object { $_.Data.name -eq $n }
    if (-not $hit) { throw "unknown driver $n (tools\build.ps1 -List)" }
    $hit
}

$script:openbootDir = if ([IO.Path]::IsPathRooted($OpenBoot)) { $OpenBoot } else { Join-Path $root $OpenBoot }
if (-not (Test-Path (Join-Path $script:openbootDir 'shared'))) { throw "no OpenBoot sources in $($script:openbootDir): git submodule update --init" }
if (-not [IO.Path]::IsPathRooted($Out)) { $Out = Join-Path $root $Out }
$k = if ($Kit -eq 'ewdk') { Use-Ewdk } else { Install-Kit $KitCache }
Use-Compiler
$env:PATH = ($k.Tools -join ';') + ';' + $env:PATH
$clVersion = (Get-Item (Get-Command cl.exe).Source).VersionInfo.FileVersion
Write-Host "kit: $($k.Name); compiler $clVersion"

# A tree copied to a build machine without its .git gets the commit ids through the environment (tools/remote-build.sh).
function Get-Commit([string]$Dir, [string]$Given) {
    if ($Given) { return $Given }
    if (-not (Get-Command git.exe -ErrorAction SilentlyContinue) -or -not (Test-Path (Join-Path $Dir '.git'))) { return $null }
    return (& git.exe -C $Dir rev-parse HEAD)
}
$packages = @()
foreach ($c in $chosen) {
    $d = $c.Data
    $label = $d.name
    if ($Variant) {
        $v = Get-Prop (Get-Prop $d 'variants' ([pscustomobject]@{})) $Variant
        if (-not $v) { throw "$($d.name) has no variant $Variant" }
        foreach ($p in $v.PSObject.Properties) { $d | Add-Member -Force -NotePropertyName $p.Name -NotePropertyValue $p.Value }
        $label = "$($d.name)-$Variant"
    }
    Write-Host "== $label $($d.version)"
    $dir = Join-Path $Out $label
    Build-Driver $d $c.Dir $dir $k
    $files = [ordered]@{}
    Get-ChildItem (Join-Path $dir 'package') | Sort-Object Name | ForEach-Object {
        $files[$_.Name] = (Get-FileHash -Algorithm SHA256 $_.FullName).Hash.ToLowerInvariant()
    }
    $packages += [ordered]@{ name = $d.name; variant = $Variant; version = $d.version; directory = "$label/package"; files = $files }
    Write-Host "$label`: ok"
}
$manifest = [ordered]@{
    format = 1; signed = $false; source = Get-Commit $root $env:OB_SOURCE_COMMIT; openboot = Get-Commit $script:openbootDir $env:OB_OPENBOOT_COMMIT
    kit = $k.Name; compiler = $clVersion; packages = $packages
}
[IO.File]::WriteAllText((Join-Path $Out 'manifest.json'), (($manifest | ConvertTo-Json -Depth 6) -replace "`r`n", "`n") + "`n")
$sums = Get-ChildItem $Out -Recurse -File | Where-Object { $_.Name -ne 'SHA256SUMS' } | Sort-Object FullName | ForEach-Object {
    (Get-FileHash -Algorithm SHA256 $_.FullName).Hash.ToLowerInvariant() + '  ' + $_.FullName.Substring($Out.TrimEnd('\').Length + 1).Replace('\', '/')
}
[IO.File]::WriteAllText((Join-Path $Out 'SHA256SUMS'), ($sums -join "`n") + "`n")
Write-Host "build: $($packages.Count) package(s) in $Out"
