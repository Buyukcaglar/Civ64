[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$amigaRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$amigaOutput = Join-Path $amigaRoot 'claude\port\build\amiga-analysis'
$amigaProjects = Join-Path $amigaOutput 'ghidra'
$amigaName = 'AmigaGraphics-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
New-Item -ItemType Directory -Force -Path $amigaProjects | Out-Null
# Use the same exclusive operation lock as Civ-Ghidra.Common.ps1. That driver's
# environment probe audits CIVWIN; this Amiga-only analysis must not touch CIVWIN.
$amigaLockPath = Join-Path $amigaRoot 'analysis\ghidra\.automation.lock'
$amigaLock = [IO.File]::Open($amigaLockPath, 'OpenOrCreate', 'ReadWrite', 'None')
$amigaPreviousJava = $env:JAVA_HOME
try {
    $env:JAVA_HOME = Join-Path $amigaRoot 'tools\jdk-21.0.12.1+1'
    $amigaAnalyzer = Join-Path $amigaRoot 'tools\ghidra_12.1.3_PUBLIC\support\analyzeHeadless.bat'
    & $amigaAnalyzer $amigaProjects $amigaName -import (Join-Path $amigaOutput 'hunk-000.bin') `
        -loader BinaryLoader -processor '68000:BE:32:MC68020' -noanalysis `
        -scriptPath $PSScriptRoot -postScript AmigaGraphicsAnalysis.java $amigaOutput `
        -log (Join-Path $amigaOutput 'ghidra.log') `
        -scriptlog (Join-Path $amigaOutput 'script.log')
    if ($LASTEXITCODE -ne 0) { throw "Amiga static analysis failed: $LASTEXITCODE" }
}
finally {
    $env:JAVA_HOME = $amigaPreviousJava
    $amigaLock.Dispose()
}
