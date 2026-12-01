param([Parameter(Mandatory=$true)][string]$CfRef)
$ErrorActionPreference = 'Stop'
# CfRef must contain the reference DLLs from the Windows CE .NET Compact Framework 2.0 SDK.
$names = @('mscorlib.dll','System.dll','System.Drawing.dll','System.Windows.Forms.dll')
foreach ($name in $names) { if (!(Test-Path (Join-Path $CfRef $name))) { throw "Missing Compact Framework reference: $name" } }
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v2.0.50727\csc.exe'
if (!(Test-Path $csc)) { $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v3.5\csc.exe' }
if (!(Test-Path $csc)) { throw 'CLR2 C# compiler not found. Use .NET Framework 2.0 or 3.5 compiler for CF2 device build.' }
Push-Location $PSScriptRoot
try {
 $refs = $names | ForEach-Object { '/reference:' + (Join-Path $CfRef $_) }
 & $csc /noconfig /nostdlib+ /target:winexe /platform:x86 /optimize+ /out:ThorVT100.exe $refs Screen.cs WinCeSerial.cs Program.cs
 if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
 Write-Output 'Built ThorVT100.exe; device validation on Windows CE is still required.'
} finally { Pop-Location }
