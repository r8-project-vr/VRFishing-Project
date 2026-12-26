$ErrorActionPreference = 'Stop'
$fw = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$metadata = Get-ChildItem -Path "${env:ProgramFiles(x86)}\Windows Kits\10\UnionMetadata\*\Windows.winmd" |
    Where-Object { $_.Directory.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Directory.Name } -Descending | Select-Object -First 1
if (!$metadata) { throw 'Windows SDK Windows.winmd missing' }
$bin = Join-Path $PSScriptRoot 'Binaries'
New-Item -ItemType Directory -Path $bin -Force | Out-Null
$refs = 'System','System.Core','System.Runtime.WindowsRuntime','System.Runtime','System.Threading.Tasks','System.Runtime.InteropServices.WindowsRuntime'
$references = $refs | ForEach-Object { "/r:$fw\$_.dll" }
& "$fw\csc.exe" /nologo /optimize+ /platform:x64 /target:exe /codepage:65001 /utf8output /warnaserror+ "/out:$bin\BleRawReader.exe" "/r:$($metadata.FullName)" @references "$PSScriptRoot\Reader.cs"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Output "$bin\BleRawReader.exe"
