[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$ataristRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
$ataristOutput = Join-Path $ataristRoot 'claude\port\build\atarist-analysis'
$ataristProjects = Join-Path $ataristOutput 'ghidra'
$ataristName = 'AtariGraphics-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
New-Item -ItemType Directory -Force -Path $ataristProjects | Out-Null
# Use the same exclusive operation lock as Civ-Ghidra.Common.ps1. That driver's
# environment probe audits CIVWIN; this Atari-only analysis must not touch CIVWIN.
$ataristLockPath = Join-Path $ataristRoot 'analysis\ghidra\.automation.lock'
$ataristLock = [IO.File]::Open($ataristLockPath, 'OpenOrCreate', 'ReadWrite', 'None')
$ataristPreviousJava = $env:JAVA_HOME
try {
    $env:JAVA_HOME = Join-Path $ataristRoot 'tools\jdk-21.0.12.1+1'
    $ataristAnalyzer = Join-Path $ataristRoot 'tools\ghidra_12.1.3_PUBLIC\support\analyzeHeadless.bat'
    & $ataristAnalyzer $ataristProjects $ataristName -import (Join-Path $ataristOutput 'program.bin') `
        -loader BinaryLoader -processor '68000:BE:32:default' -noanalysis `
        -scriptPath $PSScriptRoot -postScript AtariGraphicsAnalysis.java $ataristOutput `
        -log (Join-Path $ataristOutput 'ghidra.log') `
        -scriptlog (Join-Path $ataristOutput 'script.log')
    if ($LASTEXITCODE -ne 0) { throw "Atari static analysis failed: $LASTEXITCODE" }
}
finally {
    $env:JAVA_HOME = $ataristPreviousJava
    $ataristLock.Dispose()
}

